#pragma once

#include "sonymedia.h"
#include <QImage>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

namespace AstroSony {

// Lives on the Sony worker thread. The owner must call stopForDisconnect before
// releasing the SDK handle and discard callbacks from older connection epochs.
class SonyMediaSession final : public QObject {
    Q_OBJECT
public:
    explicit SonyMediaSession(QObject *parent = nullptr);
    void startLiveView(SCRSDK::CrDeviceHandle handle);
    void stopLiveView();
    void acknowledgeFrame();
    // Pass the expected extensions from confirmed camera quality and PC-save
    // settings; empty means completion cannot be inferred from a callback.
    void capture(SCRSDK::CrDeviceHandle handle, const QString &directory,
                 const QStringList &expectedExtensions = {}, qint64 exposureDurationMs = 0);
    void transferCompleted(const QString &filename, CrInt32u type);
    void stopForDisconnect();

signals:
    void frameReady(const QImage &image);
    void capturedImageReady(const QImage &image, const QString &filename);
    void fileTransferred(const QString &filename);
    void captureStateChanged(bool pending, const QString &message);
    void errorOccurred(const QString &message);

private:
    void pollFrame();
    void releasePressedShutter();
    void reportError(const SonyMedia::Result &result);

    QTimer liveTimer_;
    QTimer shutterTimer_;
    QTimer captureTimer_;
    SCRSDK::CrDeviceHandle handle_ = 0;
    SCRSDK::CrDeviceHandle pressedHandle_ = 0;
    QStringList transferDirectories_;
    QString pendingDirectory_;
    QSet<QString> expectedExtensions_;
    QSet<QString> receivedExtensions_;
    bool capturePending_ = false;
    bool frameOutstanding_ = false;
    bool liveErrorReported_ = false;
};

} // namespace AstroSony
