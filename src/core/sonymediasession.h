#pragma once

#include "sonymedia.h"
#include "bulbexposuretimer.h"
#include "capturefilename.h"
#include <QImage>
#include <QDate>
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <functional>

namespace AstroSony {

// Lives on the Sony worker thread. The owner must call stopForDisconnect before
// releasing the SDK handle and discard callbacks from older connection epochs.
class SonyMediaSession final : public QObject {
    Q_OBJECT
public:
    explicit SonyMediaSession(QObject *parent = nullptr,
                              std::function<QDate()> dateProvider = QDate::currentDate);
    QString pendingStagingDirectory() const { return pendingDirectory_; }
    bool bulbActive() const { return bulbTimer_.active(); }
    void startLiveView(SCRSDK::CrDeviceHandle handle);
    void stopLiveView();
    void acknowledgeFrame();
    // Pass the expected extensions from confirmed camera quality and PC-save
    // settings; empty means completion cannot be inferred from a callback.
    void capture(SCRSDK::CrDeviceHandle handle, const QString &directory,
                 const QStringList &expectedExtensions = {}, qint64 exposureDurationMs = 0,
                 bool bulb = false, bool cameraOnly = false, bool cardRequired = false,
                 CaptureFrameType frameType = CaptureFrameType::Light, bool handOff = false);
    void cameraCaptureCompleted();
    void cameraStorageError();
    void cancelCapture();
    void transferCompleted(const QString &filename, CrInt32u type);
    void stopForDisconnect();

signals:
    void frameReady(const QImage &image);
    void capturedImageReady(const QImage &image, const QString &filename);
    void fileTransferred(const QString &filename);
    void verifiedTransfer(const QString &filename);
    void shutterRequested(qint64 utcMs);
    void captureStateChanged(bool pending, const QString &message);
    // Emitted once per accepted capture before its pending state is cleared.
    // False also covers unknown results; callers must never retry automatically.
    void captureOutcome(bool success);
    void captureRejected(const QString &reason);
    void diagnosticMessage(const QString &message);
    void exposureProgress(qint64 elapsedMs, qint64 remainingMs);
    // The camera state is uncertain and must be reset by disconnecting.
    void captureNeedsReset();
    void errorOccurred(const QString &message);

private:
    void pollFrame();
    bool releasePressedShutter();
    void reportError(const SonyMedia::Result &result);
    bool organizeCompletedFiles();
    QString retainClientOriginal(const QString &source);
    void finishIfTransfersComplete();
    void pollCardWriting();
    void handleReleaseFailure();
    void finishBulb(bool cancelled);
    void reportStagedFiles();
    bool beginAutofocus(SCRSDK::CrDeviceHandle handle, const QString &directory,
                        const QStringList &extensions, qint64 duration, bool bulb,
                        bool cameraOnly, bool cardRequired, CaptureFrameType frameType);
    void pollAutofocus();
    bool releaseAutofocus();

    QTimer liveTimer_;
    QTimer shutterTimer_;
    QTimer captureTimer_;
    QTimer autofocusTimer_;
    QTimer cardWritingTimer_;
    QElapsedTimer autofocusClock_;
    BulbExposureTimer bulbTimer_;
    QElapsedTimer bulbExposureClock_;
    QElapsedTimer captureCommandClock_;
    qint64 earliestCaptureEventMs_ = 0;
    SCRSDK::CrDeviceHandle handle_ = 0;
    SCRSDK::CrDeviceHandle pressedHandle_ = 0;
    SCRSDK::CrDeviceHandle captureHandle_ = 0;
    QStringList transferDirectories_;
    QString pendingDirectory_;
    QString pendingDestination_;
    QDate pendingDate_;
    QMap<QString, QString> receivedFiles_;
    std::function<QDate()> dateProvider_;
    QSet<QString> expectedExtensions_;
    QSet<QString> receivedExtensions_;
    bool capturePending_ = false;
    bool frameOutstanding_ = false;
    bool liveErrorReported_ = false;
    bool stoppingForDisconnect_ = false;
    bool resumeLiveAfterBulb_ = false;
    bool captureUncertain_ = false;
    bool bulbCapture_ = false;
    bool cameraOnly_ = false;
    bool handOff_ = false;
    bool cardRequired_ = false;
    bool cardCaptured_ = false;
    bool cardReady_ = false;
    bool cardWaitReported_ = false;
    bool cardWritingKnown_[2] = {};
    CaptureFrameType pendingFrameType_ = CaptureFrameType::Light;
    SCRSDK::CrDeviceHandle autofocusHandle_ = 0;
    SCRSDK::CrDataType autofocusPropertyType_ = SCRSDK::CrDataType_UInt16;
    bool autofocusBypass_ = false;
    bool autofocusReleasePriority_ = false;
    QString autofocusDirectory_;
    QStringList autofocusExtensions_;
    qint64 autofocusDuration_ = 0;
    bool autofocusBulb_ = false;
    bool autofocusCameraOnly_ = false;
    bool autofocusCardRequired_ = false;
    CaptureFrameType autofocusFrameType_ = CaptureFrameType::Light;
};

} // namespace AstroSony
