#pragma once

#include <CameraRemote_SDK.h>
#include <QByteArray>
#include <QString>

namespace AstroSony::SonyMedia {

// The SDK status is preserved even on error. A non-empty problem describes a
// local validation failure, rather than an SDK error.
struct Result {
    SCRSDK::CrError sdkError = SCRSDK::CrError_None;
    QString operation;
    QString problem;
    bool ok() const { return sdkError == SCRSDK::CrError_None && problem.isEmpty(); }
};

struct LiveFrame {
    Result result;
    QByteArray jpeg;
    CrInt32u frameNumber = 0;
};

// These functions are synchronous and must run on the camera worker thread,
// while the handle is connected. The caller owns scheduling, callbacks,
// disconnection and image decoding. No function retries or starts a capture.
LiveFrame readLiveFrame(SCRSDK::CrDeviceHandle handle);
Result setSaveDirectory(SCRSDK::CrDeviceHandle handle, const QString &directory);

// Only call in response to a user's capture action. A successful command only
// acknowledges submission: completion and transfer arrive asynchronously.
// Once Down succeeds, the caller must attempt Up even if capture is cancelled.
Result pressShutter(SCRSDK::CrDeviceHandle handle);
Result releaseShutter(SCRSDK::CrDeviceHandle handle);

} // namespace AstroSony::SonyMedia
