#pragma once

#include "camerabackend.h"
#include "capturefilename.h"
#include <QImage>

class QThread;

namespace AstroSony {
class SonyWorker;

// Public methods are called on the owning thread; all SDK work runs on a
// dedicated worker. SonyCamera never substitutes simulator results.
class SonyCamera final : public CameraBackend {
    Q_OBJECT
public:
    explicit SonyCamera(QObject *parent = nullptr, int retryMs = 3000,
                        int connectionTimeoutMs = 15000, int disconnectTimeoutMs = 10000);
    ~SonyCamera() override;

    void discover() override;
    void connectCamera(const QString &id) override;
    void disconnectCamera() override;
    void setProperty(const QString &id, const QString &value) override;
    void capture(int exposureMs) override;
    void cancelCapture() override;
    void startLiveView();
    void stopLiveView();
    void acknowledgeLiveViewFrame();
    void captureToDirectory(const QString &directory, int bulbSeconds = 0, CaptureFrameType frameType = CaptureFrameType::Light);
    // One client-owned temporary original. Require exact readback immediately
    // before capture and never apply the standalone camera-only deletion policy.
    void captureForClient(const QString &shutter, const QString &format, int bulbSeconds,
                          CaptureFrameType frameType);
    // Begin asynchronous teardown before destroying this backend. Do not close
    // the application until shutdownFinished is emitted.
    void beginShutdown();

signals:
    // True until the SDK has confirmed a terminal result and cleanup.
    void operationBusyChanged(bool busy);
    void reconnectionChanged(bool active);
    void statusChanged(const QString &message);
    void diagnosticMessage(const QString &message);
    void shutdownFinished();
    // SDK did not deliver a required terminal callback. Resources remain alive
    // until process exit; it is safe for the GUI to close without freeing them.
    void shutdownDeferred();
    void liveViewFrame(const QImage &image);
    void capturedImage(const QImage &image, const QString &filename);
    void fileTransferred(const QString &filename);
    void verifiedTransfer(const QString &filename);
    void shutterRequested(qint64 utcMs);
    void captureStateChanged(bool pending, const QString &message);
    void captureOutcome(bool success);
    void exposureProgress(qint64 elapsedMs, qint64 remainingMs);

private:
    QThread *thread_;
    SonyWorker *worker_;
    bool shutdownRequested_ = false;
};
} // namespace AstroSony
