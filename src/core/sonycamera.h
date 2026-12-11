#pragma once

#include "camerabackend.h"

class QThread;

namespace AstroSony {
class SonyWorker;

// Public methods are called on the owning thread; all SDK work runs on a
// dedicated worker. SonyCamera never substitutes simulator results.
class SonyCamera final : public CameraBackend {
    Q_OBJECT
public:
    explicit SonyCamera(QObject *parent = nullptr);
    ~SonyCamera() override;

    void discover() override;
    void connectCamera(const QString &id) override;
    void disconnectCamera() override;
    void setProperty(const QString &id, const QString &value) override;
    void capture(int exposureMs) override;
    void cancelCapture() override;
    // Begin asynchronous teardown before destroying this backend. Do not close
    // the application until shutdownFinished is emitted.
    void beginShutdown();

signals:
    // True until the SDK has confirmed a terminal result and cleanup.
    void operationBusyChanged(bool busy);
    void shutdownFinished();

private:
    QThread *thread_;
    SonyWorker *worker_;
    bool shutdownRequested_ = false;
};
} // namespace AstroSony
