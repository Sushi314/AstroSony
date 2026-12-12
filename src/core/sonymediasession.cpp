#include "sonymediasession.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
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

SonyMediaSession::SonyMediaSession(QObject *parent, std::function<QDate()> dateProvider)
    : QObject(parent), dateProvider_(std::move(dateProvider))
{
    liveTimer_.setParent(this);
    shutterTimer_.setParent(this);
    captureTimer_.setParent(this);
    bulbTimer_.setParent(this);
    liveTimer_.setInterval(100);
    connect(&liveTimer_, &QTimer::timeout, this, &SonyMediaSession::pollFrame);
    shutterTimer_.setSingleShot(true);
    connect(&shutterTimer_, &QTimer::timeout, this, [this] {
        if (!releasePressedShutter()) handleReleaseFailure();
        else finishIfTransfersComplete();
    });
    captureTimer_.setSingleShot(true);
    captureTimer_.setObjectName(QStringLiteral("sonyCaptureTimeout"));
    connect(&captureTimer_, &QTimer::timeout, this, [this] {
        // A missing callback does not prove the camera is idle: request a
        // connection reset and retain every staged file for recovery.
        if (!capturePending_) return;
        if (bulbCapture_) emit diagnosticMessage(tr("BULB transfer did not complete within the allowed time; capture outcome is unknown."));
        capturePending_ = false;
        captureUncertain_ = true;
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Capture transfer timed out; result unknown. Resetting camera connection."));
        reportStagedFiles();
        emit captureNeedsReset();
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
                               const QStringList &expectedExtensions, qint64 exposureDurationMs, bool bulb)
{
    if (bulb) emit diagnosticMessage(tr("BULB requested duration: %1 ms.").arg(exposureDurationMs));
    if (pressedHandle_ || capturePending_) {
        const QString message = tr("A capture is already in progress; the new request was rejected.");
        emit errorOccurred(message);
        emit captureRejected(message);
        return;
    }
    if (!handle || captureUncertain_) {
        emit errorOccurred(tr("The camera is unavailable or its capture state is unknown."));
        emit captureOutcome(false);
        return;
    }
    const QFileInfo base(directory);
    if (bulb && exposureDurationMs <= 0) {
        emit errorOccurred(tr("A positive BULB exposure duration is required."));
        emit captureOutcome(false);
        return;
    }
    if (directory.isEmpty() || !base.exists() || !base.isDir() || !base.isWritable()) {
        emit errorOccurred(tr("The save directory does not exist or is not writable."));
        emit captureOutcome(false);
        return;
    }
    const QString stagingRoot = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                                    .filePath(QStringLiteral("capture-staging"));
    if (!QDir().mkpath(stagingRoot)) {
        emit errorOccurred(tr("Could not create the private transfer staging directory: %1").arg(stagingRoot));
        emit captureOutcome(false);
        return;
    }
    const QString captureDirectory = QDir(stagingRoot).filePath(
        QStringLiteral("AstroSony-") + QUuid::createUuid().toString(QUuid::Id128));
    std::error_code filesystemError;
#ifdef _WIN32
    const std::filesystem::path nativePath(captureDirectory.toStdWString());
#else
    const std::filesystem::path nativePath(QFile::encodeName(captureDirectory).constData());
#endif
    if (!std::filesystem::create_directory(nativePath, filesystemError)) {
        emit errorOccurred(tr("Could not create a unique capture directory: %1").arg(captureDirectory));
        emit captureOutcome(false);
        return;
    }
    // Keep even an empty capture directory on failure: a transfer may still be
    // in flight or the SDK may deliver a delayed callback.
    const auto save = SonyMedia::setSaveDirectory(handle, captureDirectory);
    if (!save.ok()) { reportError(save); emit captureOutcome(false); return; }
    transferDirectories_.append(captureDirectory);
    const QDate exposureDate = dateProvider_();
    if (!exposureDate.isValid()) {
        emit errorOccurred(tr("Could not determine the local capture date."));
        emit captureOutcome(false);
        return;
    }
    if (bulb) {
        resumeLiveAfterBulb_ = liveTimer_.isActive();
        liveTimer_.stop();
    }
    bulbCapture_ = bulb;
    QElapsedTimer exposureClock;
    exposureClock.start(); // Includes latency of the synchronous SDK Down call.
    if (bulb) {
        bulbExposureClock_.start();
        emit diagnosticMessage(tr("BULB exposure start: issuing shutter Down."));
    }
    const auto press = SonyMedia::pressShutter(handle);
    const qint64 downLatencyMs = exposureClock.elapsed();
    if (bulb) {
        emit diagnosticMessage(tr("BULB shutter Down returned 0x%1 after %2 ms.")
                               .arg(static_cast<quint32>(press.sdkError), 8, 16, QLatin1Char('0'))
                               .arg(downLatencyMs));
    }
    if (bulb && downLatencyMs >= 100) {
        emit diagnosticMessage(tr("SDK shutter Down took %1 ms; release cannot be sent while the SDK call is blocked.")
                               .arg(downLatencyMs));
    }
    if (!press.ok()) {
        reportError(press);
        emit diagnosticMessage(tr("SDK shutter Down returned 0x%1; requesting a best-effort Up because the camera state is unknown.")
                               .arg(static_cast<quint32>(press.sdkError), 8, 16, QLatin1Char('0')));
        const auto release = SonyMedia::releaseShutter(handle);
        emit diagnosticMessage(tr("Best-effort SDK shutter Up returned 0x%1; camera-side termination is unconfirmed.")
                               .arg(static_cast<quint32>(release.sdkError), 8, 16, QLatin1Char('0')));
        if (bulb) emit diagnosticMessage(tr("BULB best-effort release returned %1 ms after the shutter Down request.")
                                         .arg(bulbExposureClock_.elapsed()));
        if (!release.ok()) reportError(release);
        captureUncertain_ = true;
        emit captureOutcome(false);
        emit captureNeedsReset();
        return;
    }
    pendingDirectory_ = captureDirectory;
    pendingDestination_ = base.absoluteFilePath();
    pendingDate_ = exposureDate;
    receivedFiles_.clear();
    expectedExtensions_.clear();
    receivedExtensions_.clear();
    for (const QString &extension : expectedExtensions) {
        const QString normalized = normalizedExtension(extension);
        if (!normalized.isEmpty()) expectedExtensions_.insert(normalized);
    }
    capturePending_ = true;
    constexpr qint64 transferAllowanceMs = 120000;
    // Long-exposure noise reduction may occupy the camera for another full
    // exposure duration before the transfer can start. This allowance avoids
    // calling an otherwise normal long BULB capture a transfer failure.
    const qint64 multiplier = bulb ? 2 : 1;
    const qint64 maxExposureMs = (std::numeric_limits<int>::max() - transferAllowanceMs) / multiplier;
    const auto timeoutMs = qBound(qint64(0), exposureDurationMs, maxExposureMs) * multiplier
                           + transferAllowanceMs;
    captureTimer_.start(static_cast<int>(timeoutMs));
    emit captureStateChanged(true, bulb ? tr("BULB exposure in progress.") : tr("Waiting for capture transfer."));
    pressedHandle_ = handle;
    if (bulb) {
        const qint64 offsetMs = exposureClock.elapsed();
        const qint64 remainingMs = qMax(qint64(0), exposureDurationMs - offsetMs);
        if (remainingMs == 0) {
            emit exposureProgress(exposureDurationMs, 0);
            finishBulb(false);
        } else {
            bulbTimer_.start(remainingMs,
                [this, offsetMs, exposureDurationMs](qint64 elapsed, qint64) {
                    const auto total = qMin(exposureDurationMs, offsetMs + elapsed);
                    emit exposureProgress(total, qMax(qint64(0), exposureDurationMs - total));
                },
                [this](bool cancelled) { finishBulb(cancelled); });
        }
    } else {
        shutterTimer_.start(35);
    }
}

void SonyMediaSession::finishBulb(bool cancelled)
{
    if (cancelled) {
        emit diagnosticMessage(stoppingForDisconnect_
            ? tr("BULB cancelled due to disconnection or shutdown; requesting shutter Up.")
            : tr("BULB cancellation requested; requesting shutter Up."));
    }
    const bool released = releasePressedShutter();
    if (cancelled || !released) {
        captureUncertain_ = true;
        if (capturePending_) {
            captureTimer_.stop();
            capturePending_ = false;
            emit captureOutcome(false);
            emit captureStateChanged(false, tr("Exposure interrupted; camera state and result are unknown."));
            reportStagedFiles();
        }
        if (!stoppingForDisconnect_) emit captureNeedsReset();
    } else {
        emit captureStateChanged(true, tr("BULB release requested; waiting for image transfer."));
        if (resumeLiveAfterBulb_ && handle_) liveTimer_.start();
        finishIfTransfersComplete();
    }
    resumeLiveAfterBulb_ = false;
}

bool SonyMediaSession::releasePressedShutter()
{
    shutterTimer_.stop();
    if (!pressedHandle_) return true;
    const auto handle = pressedHandle_;
    pressedHandle_ = 0;
    const qint64 elapsedBeforeRelease = bulbCapture_ && bulbExposureClock_.isValid()
                                            ? bulbExposureClock_.elapsed() : -1;
    const auto release = SonyMedia::releaseShutter(handle);
    if (elapsedBeforeRelease >= 0) {
        emit diagnosticMessage(tr("BULB shutter Up returned 0x%1; command interval %2 ms, release returned at %3 ms. Camera-side shutter timing is unconfirmed.")
                               .arg(static_cast<quint32>(release.sdkError), 8, 16, QLatin1Char('0'))
                               .arg(elapsedBeforeRelease).arg(bulbExposureClock_.elapsed()));
    }
    if (!release.ok()) {
        reportError(release);
        return false;
    }
    return true;
}

void SonyMediaSession::handleReleaseFailure()
{
    if (!capturePending_) return;
    captureTimer_.stop();
    capturePending_ = false;
    captureUncertain_ = true;
    emit captureOutcome(false);
    emit captureStateChanged(false, tr("Shutter release failed; camera state and result are unknown."));
    reportStagedFiles();
    if (!stoppingForDisconnect_) emit captureNeedsReset();
}

void SonyMediaSession::cancelCapture()
{
    if (bulbCapture_ && capturePending_ && !bulbTimer_.active())
        emit diagnosticMessage(tr("BULB capture cancellation requested while waiting for image transfer; result is unknown."));
    if (bulbTimer_.active()) {
        bulbTimer_.cancel();
    } else if (capturePending_) {
        releasePressedShutter();
        if (capturePending_) {
            captureTimer_.stop();
            capturePending_ = false;
            captureUncertain_ = true;
            emit captureOutcome(false);
            emit captureStateChanged(false, tr("Capture stopped; its result is unknown."));
            reportStagedFiles();
            emit captureNeedsReset();
        }
    }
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
    const QString suffix = normalizedExtension(QFileInfo(path).suffix());
    if (capturePending_ && QFileInfo(path).absolutePath() == pendingDirectory_
        && expectedExtensions_.contains(suffix)) {
        if (bulbCapture_) emit diagnosticMessage(tr("BULB transfer callback received: %1.").arg(QFileInfo(path).fileName()));
        receivedExtensions_.insert(suffix);
        receivedFiles_.insert(suffix, path);
        finishIfTransfersComplete();
        return;
    }
    if (transferDirectories_.contains(QFileInfo(path).absolutePath())) {
        emit errorOccurred(tr("Unmatched image transfer retained for recovery: %1").arg(path));
        return;
    }
    // Other image callbacks are not evidence that the current capture finished.
    emit fileTransferred(path);
}

void SonyMediaSession::finishIfTransfersComplete()
{
    if (!capturePending_ || pressedHandle_ || expectedExtensions_.isEmpty()
        || !receivedExtensions_.contains(expectedExtensions_)) return;
    captureTimer_.stop();
    capturePending_ = false;
    const bool success = organizeCompletedFiles();
    if (bulbCapture_) emit diagnosticMessage(success
        ? tr("BULB transfer complete; all expected files were verified and saved.")
        : tr("BULB transfer finalization failed; capture outcome is not successful."));
    emit captureOutcome(success);
    emit captureStateChanged(false, success ? tr("Capture files saved.")
                                            : tr("Capture transfer could not be finalized; staged files were retained."));
}

void SonyMediaSession::stopForDisconnect()
{
    stoppingForDisconnect_ = true;
    stopLiveView();
    bulbTimer_.cancel();
    releasePressedShutter();
    if (capturePending_) {
        captureTimer_.stop();
        capturePending_ = false;
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Capture interrupted; its result is unknown."));
        reportStagedFiles();
    }
    stoppingForDisconnect_ = false;
    captureUncertain_ = false;
}

void SonyMediaSession::reportStagedFiles()
{
    if (!pendingDirectory_.isEmpty()
        && !QDir(pendingDirectory_).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty()) {
        emit errorOccurred(tr("Incomplete capture files remain for recovery at %1.").arg(pendingDirectory_));
    }
}

bool SonyMediaSession::organizeCompletedFiles()
{
    const QString destination = QDir(pendingDestination_).filePath(pendingDate_.toString(Qt::ISODate));
    if (!QDir().mkpath(destination)) {
        emit errorOccurred(tr("Could not create the date directory: %1. Staged files remain at %2.")
                           .arg(destination, pendingDirectory_));
        return false;
    }
    // Reserve the same numeric suffix for every file belonging to this capture.
    // QFile::copy refuses to replace existing files even if another process races us.
    QStringList targets;
    for (int index = 0; index < 100000; ++index) {
        targets.clear();
        bool exists = false;
        for (const QString &source : receivedFiles_) {
            const QFileInfo info(source);
            const QString name = info.completeBaseName()
                + (index ? QStringLiteral("_%1").arg(index) : QString())
                + QLatin1Char('.') + info.suffix();
            const QString target = QDir(destination).filePath(name);
            if (QFileInfo::exists(target) || targets.contains(target, Qt::CaseInsensitive)) {
                exists = true;
                break;
            }
            targets.append(target);
        }
        if (!exists) break;
        targets.clear();
    }
    if (targets.size() != receivedFiles_.size()) {
        emit errorOccurred(tr("No available filename was found. Staged files remain at %1.").arg(pendingDirectory_));
        return false;
    }
    QStringList copied;
    int i = 0;
    for (const QString &source : receivedFiles_) {
        const QString target = targets.at(i++);
        if (!QFile::copy(source, target)) {
            for (const auto &file : copied) QFile::remove(file);
            emit errorOccurred(tr("Could not copy %1 without overwriting an existing file. Staged files remain at %2.")
                               .arg(source, pendingDirectory_));
            return false;
        }
        copied.append(target);
        QFile original(source), copy(target);
        bool matches = original.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly)
                       && original.size() > 0 && original.size() == copy.size();
        while (matches && !original.atEnd()) {
            const QByteArray bytes = original.read(1024 * 1024);
            if (bytes.isEmpty() || copy.read(bytes.size()) != bytes) matches = false;
        }
        if (!matches || original.error() != QFileDevice::NoError || copy.error() != QFileDevice::NoError) {
            original.close(); copy.close();
            for (const auto &file : copied) QFile::remove(file);
            emit errorOccurred(tr("Copy verification failed. Staged files remain at %1.").arg(pendingDirectory_));
            return false;
        }
    }
    for (const auto &source : receivedFiles_) QFile::remove(source);
    QDir().rmdir(pendingDirectory_); // Never remove unknown or incomplete files.
    transferDirectories_.removeAll(pendingDirectory_);
    for (const auto &target : targets) emit fileTransferred(target);
    return true;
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
