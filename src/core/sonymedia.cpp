#include "sonymedia.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdint>
#include <string>

namespace AstroSony::SonyMedia {
namespace {
constexpr CrInt32u maxFrameBufferBytes = 64u * 1024u * 1024u;

Result command(SCRSDK::CrDeviceHandle handle, SCRSDK::CrCommandParam param,
               const QString &operation)
{
    return {SCRSDK::SendCommand(handle, SCRSDK::CrCommandId_Release, param), operation, {}};
}
} // namespace

LiveFrame readLiveFrame(SCRSDK::CrDeviceHandle handle)
{
    LiveFrame frame;
    frame.result.operation = QStringLiteral("GetLiveViewImageInfo");
    SCRSDK::CrImageInfo info;
    frame.result.sdkError = SCRSDK::GetLiveViewImageInfo(handle, &info);
    if (frame.result.sdkError != SCRSDK::CrError_None) return frame;

    const auto bufferSize = info.GetBufferSize();
    if (bufferSize == 0 || bufferSize > maxFrameBufferBytes) {
        frame.result.problem = QStringLiteral("Invalid live-view buffer size.");
        return frame;
    }

    QByteArray buffer(static_cast<qsizetype>(bufferSize), Qt::Uninitialized);
    SCRSDK::CrImageDataBlock image;
    image.SetData(reinterpret_cast<CrInt8u *>(buffer.data()));
    image.SetSize(bufferSize);
    frame.result.operation = QStringLiteral("GetLiveViewImage");
    frame.result.sdkError = SCRSDK::GetLiveViewImage(handle, &image);
    if (frame.result.sdkError != SCRSDK::CrError_None) return frame;

    const auto size = image.GetImageSize();
    const auto start = reinterpret_cast<std::uintptr_t>(buffer.constData());
    const auto data = reinterpret_cast<std::uintptr_t>(image.GetImageData());
    if (size == 0 || data < start || data - start > bufferSize ||
        size > bufferSize - (data - start)) {
        frame.result.problem = QStringLiteral("Live-view image data is empty or outside its buffer.");
        return frame;
    }
    frame.jpeg = QByteArray(reinterpret_cast<const char *>(image.GetImageData()),
                            static_cast<qsizetype>(size));
    frame.frameNumber = image.GetFrameNo();
    return frame;
}

Result setSaveDirectory(SCRSDK::CrDeviceHandle handle, const QString &directory)
{
    Result result;
    result.operation = QStringLiteral("SetSaveInfo");
    const QFileInfo info(directory);
    if (directory.isEmpty() || !info.exists() || !info.isDir() || !info.isWritable()) {
        result.problem = QStringLiteral("The save directory does not exist or is not writable.");
        return result;
    }
    // SDK 2.02 Auto Mode: a non-null empty prefix and -1 use the camera's
    // naming settings. Never supply an application-maintained counter.
#ifdef _WIN32
    std::wstring path = QDir::toNativeSeparators(info.absoluteFilePath()).toStdWString();
    std::wstring prefix;
    result.sdkError = SCRSDK::SetSaveInfo(handle, path.data(), prefix.data(), -1);
#else
    QByteArray path = QFile::encodeName(info.absoluteFilePath());
    QByteArray prefix(1, '\0');
    result.sdkError = SCRSDK::SetSaveInfo(handle, path.data(), prefix.data(), -1);
#endif
    return result;
}

Result pressShutter(SCRSDK::CrDeviceHandle handle)
{
    return command(handle, SCRSDK::CrCommandParam_Down, QStringLiteral("SendCommand(Release, Down)"));
}

Result releaseShutter(SCRSDK::CrDeviceHandle handle)
{
    return command(handle, SCRSDK::CrCommandParam_Up, QStringLiteral("SendCommand(Release, Up)"));
}

} // namespace AstroSony::SonyMedia
