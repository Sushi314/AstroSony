#include "sonymediasession.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QUuid>
#include <filesystem>
#include <limits>
#include <system_error>

namespace AstroSony {
namespace {
QString normalizedExtension(QString extension)
{
    extension = extension.toLower();
    if (extension.startsWith(QLatin1Char('.'))) extension.remove(0, 1);
    if (extension == QStringLiteral("jpeg")) return QStringLiteral("jpg");
    return extension;
}
} // namespace

SonyMediaSession::SonyMediaSession(QObject *parent) : QObject(parent)
{
    liveTimer_.setParent(this);
    shutterTimer_.setParent(this);
    captureTimer_.setParent(this);
    liveTimer_.setInterval(100);
    connect(&liveTimer_, &QTimer::timeout, this, &SonyMediaSession::pollFrame);
    shutterTimer_.setSingleShot(true);
    connect(&shutterTimer_, &QTimer::timeout, this, &SonyMediaSession::releasePressedShutter);
    captureTimer_.setSingleShot(true);
    captureTimer_.setObjectName(QStringLiteral("sonyCaptureTimeout"));
    connect(&captureTimer_, &QTimer::timeout, this, [this] {
        // A missing transfer callback does not prove the camera is idle. Do
        // not allow a second exposure until the user explicitly disconnects.
        emit captureStateChanged(true, tr("Capture transfer timed out; result unknown. Disconnect to reset capture."));
    });
}

void SonyMediaSession::startLiveView(SCRSDK::CrDeviceHandle handle)
{
    handle_ = handle;
    frameOutstanding_ = false;
    liveErrorReported_ = false;
    if (handle_) liveTimer_.start();
}

void SonyMediaSession::stopLiveView()
{
    liveTimer_.stop();
    frameOutstanding_ = false;
    handle_ = 0;
}

void SonyMediaSession::acknowledgeFrame()
{
    frameOutstanding_ = false;
}

void SonyMediaSession::pollFrame()
{
    if (!handle_ || frameOutstanding_) return;
    const auto frame = SonyMedia::readLiveFrame(handle_);
    if (!frame.result.ok()) {
        if (!liveErrorReported_) reportError(frame.result);
        liveErrorReported_ = true;
        return;
    }
    const QImage image = QImage::fromData(frame.jpeg, "JPEG");
    if (image.isNull()) {
        if (!liveErrorReported_) emit errorOccurred(tr("The live-view image could not be decoded."));
        liveErrorReported_ = true;
        return;
    }
    liveErrorReported_ = false;
    frameOutstanding_ = true;
    emit frameReady(image);
}

void SonyMediaSession::capture(SCRSDK::CrDeviceHandle handle, const QString &directory,
                               const QStringList &expectedExtensions, qint64 exposureDurationMs)
{
    if (!handle || pressedHandle_ || capturePending_) {
        emit errorOccurred(tr("The camera is unavailable or a capture is already in progress."));
        return;
    }
    const QFileInfo base(directory);
    if (directory.isEmpty() || !base.exists() || !base.isDir() || !base.isWritable()) {
        emit errorOccurred(tr("The save directory does not exist or is not writable."));
        return;
    }
    const QString captureDirectory = QDir(base.absoluteFilePath()).filePath(
        QStringLiteral("AstroSony-") + QUuid::createUuid().toString(QUuid::Id128));
    std::error_code filesystemError;
#ifdef _WIN32
    const std::filesystem::path nativePath(captureDirectory.toStdWString());
#else
    const std::filesystem::path nativePath(QFile::encodeName(captureDirectory).constData());
#endif
    if (!std::filesystem::create_directory(nativePath, filesystemError)) {
        emit errorOccurred(tr("Could not create a unique capture directory: %1").arg(captureDirectory));
        return;
    }
    // Keep even an empty capture directory on failure: a transfer may still be
    // in flight or the SDK may deliver a delayed callback.
    const auto save = SonyMedia::setSaveDirectory(handle, captureDirectory);
    if (!save.ok()) { reportError(save); return; }
    transferDirectories_.append(captureDirectory);
    const auto press = SonyMedia::pressShutter(handle);
    if (!press.ok()) { reportError(press); return; }
    pendingDirectory_ = captureDirectory;
    expectedExtensions_.clear();
    receivedExtensions_.clear();
    for (const QString &extension : expectedExtensions) {
        const QString normalized = normalizedExtension(extension);
        if (!normalized.isEmpty()) expectedExtensions_.insert(normalized);
    }
    capturePending_ = true;
    constexpr qint64 transferAllowanceMs = 120000;
    const qint64 maxExposureMs = std::numeric_limits<int>::max() - transferAllowanceMs;
    const auto timeoutMs = qBound(qint64(0), exposureDurationMs, maxExposureMs) + transferAllowanceMs;
    captureTimer_.start(static_cast<int>(timeoutMs));
    emit captureStateChanged(true, tr("Waiting for capture transfer."));
    pressedHandle_ = handle;
    shutterTimer_.start(35);
}

void SonyMediaSession::releasePressedShutter()
{
    shutterTimer_.stop();
    if (!pressedHandle_) return;
    const auto handle = pressedHandle_;
    pressedHandle_ = 0;
    const auto release = SonyMedia::releaseShutter(handle);
    if (!release.ok()) reportError(release);
}

void SonyMediaSession::transferCompleted(const QString &filename, CrInt32u type)
{
    // The SDK also uses this callback for settings files; 0xffffffff denotes
    // a capture image. Leave originals untouched and display only readable JPEG.
    if (type != 0xffffffffu || filename.isEmpty()) return;
    const QFileInfo input(filename);
    QString path;
    if (input.isAbsolute()) {
        path = input.absoluteFilePath();
    } else {
        // A delayed callback can arrive after a later capture has selected a
        // different folder. Never silently attribute an ambiguous name.
        for (const QString &directory : transferDirectories_) {
            const QString candidate = QDir(directory).absoluteFilePath(filename);
            if (QFileInfo::exists(candidate)) {
                if (!path.isEmpty()) {
                    emit errorOccurred(tr("Cannot determine which capture contains transferred file %1.").arg(filename));
                    return;
                }
                path = candidate;
            }
        }
        if (path.isEmpty()) {
            emit errorOccurred(tr("The transferred file could not be located: %1").arg(filename));
            return;
        }
    }
    if (!QFileInfo(path).isFile()) {
        emit errorOccurred(tr("The transferred file could not be located: %1").arg(path));
        return;
    }
    emit fileTransferred(path);
    const QString suffix = normalizedExtension(QFileInfo(path).suffix());
    if (capturePending_ && QFileInfo(path).absolutePath() == pendingDirectory_
        && expectedExtensions_.contains(suffix)) {
        receivedExtensions_.insert(suffix);
        if (receivedExtensions_.contains(expectedExtensions_)) {
            captureTimer_.stop();
            capturePending_ = false;
            emit captureStateChanged(false, tr("Expected capture files transferred."));
        }
    }
    if (suffix != QStringLiteral("jpg") && suffix != QStringLiteral("jpeg")) return;
    QImageReader reader(path, "JPEG");
    const QImage image = reader.read();
    if (!image.isNull()) emit capturedImageReady(image, path);
    else emit errorOccurred(tr("The transferred JPEG could not be displayed: %1").arg(path));
}

void SonyMediaSession::stopForDisconnect()
{
    stopLiveView();
    releasePressedShutter();
    if (capturePending_) {
        captureTimer_.stop();
        capturePending_ = false;
        emit captureStateChanged(false, tr("Capture interrupted; its result is unknown."));
    }
}

void SonyMediaSession::reportError(const SonyMedia::Result &result)
{
    if (!result.problem.isEmpty()) {
        emit errorOccurred(result.operation + QStringLiteral(": ") + result.problem);
    } else {
        emit errorOccurred(tr("%1 failed (SDK 0x%2).")
                           .arg(result.operation).arg(static_cast<quint32>(result.sdkError), 8, 16, QLatin1Char('0')));
    }
}

} // namespace AstroSony
