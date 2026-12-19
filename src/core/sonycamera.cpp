#include "sonycamera.h"
#include "sonylease.h"
#include "sonypropertyvalues.h"
#include "sonymediasession.h"

#include <CameraRemote_SDK.h>
#include <IDeviceCallback.h>
#include <QDebug>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <memory>
#include <vector>

namespace AstroSony {
namespace {
std::atomic_bool sdkInUse = false;

using PropertyKind = SonyPropertyValues::Kind;
struct PropertyDefinition {
    CrInt32u code;
    const char *id;
    const char *label;
    PropertyKind kind;
};
const PropertyDefinition propertyDefinitions[] = {
    {SCRSDK::CrDeviceProperty_ExposureProgramMode, "exposure", "Exposure mode", PropertyKind::Exposure},
    {SCRSDK::CrDeviceProperty_IsoSensitivity, "iso", "ISO", PropertyKind::Iso},
    {SCRSDK::CrDeviceProperty_ShutterSpeed, "shutter", "Shutter", PropertyKind::Shutter},
    {SCRSDK::CrDeviceProperty_FNumber, "aperture", "Aperture", PropertyKind::Aperture},
    {SCRSDK::CrDeviceProperty_FocusMode, "focus", "Focus mode", PropertyKind::Focus},
    {SCRSDK::CrDeviceProperty_StillImageStoreDestination, "storageDestination", "Save to", PropertyKind::StorageDestination},
    {SCRSDK::CrDeviceProperty_LiveView_Image_Quality, "liveViewQuality", "Live view quality", PropertyKind::LiveViewQuality},
    {SCRSDK::CrDeviceProperty_FileType, "fileType", "File format", PropertyKind::FileType},
    {SCRSDK::CrDeviceProperty_StillImageQuality, "imageQuality", "Image quality", PropertyKind::ImageQuality},
    {SCRSDK::CrDeviceProperty_BatteryRemain, "battery", "Battery", PropertyKind::Battery},
};

QString sdkError(CrInt32u code)
{
    const char *name = "unknown SDK code";
    switch (code) {
    case SCRSDK::CrError_None: name = "CrError_None"; break;
    case SCRSDK::CrError_Generic_InvalidHandle: name = "CrError_Generic_InvalidHandle"; break;
    case SCRSDK::CrError_Generic_InvalidParameter: name = "CrError_Generic_InvalidParameter"; break;
    case SCRSDK::CrError_Init: name = "CrError_Init"; break;
    case SCRSDK::CrError_Connect_Disconnected: name = "CrError_Connect_Disconnected"; break;
    case SCRSDK::CrError_Connect_TimeOut: name = "CrError_Connect_TimeOut"; break;
    case SCRSDK::CrError_Reconnect_TimeOut: name = "CrError_Reconnect_TimeOut"; break;
    case SCRSDK::CrError_Connect_FailRejected: name = "CrError_Connect_FailRejected"; break;
    case SCRSDK::CrError_Connect_FailBusy: name = "CrError_Connect_FailBusy"; break;
    case SCRSDK::CrError_Connect_Cancel: name = "CrError_Connect_Cancel"; break;
    }
    return QStringLiteral("%1 (0x%2)").arg(QString::fromLatin1(name)).arg(code, 8, 16, QLatin1Char('0'));
}

QString sonyString(const CrChar *text)
{
    if (!text) return {};
#if defined(_WIN32)
    return QString::fromWCharArray(text);
#else
    return QString::fromUtf8(text);
#endif
}

QString cameraId(const SCRSDK::ICrCameraObjectInfo *info)
{
    if (!info || !info->GetId() || !info->GetIdSize()) return {};
    const auto bytes = QByteArray(reinterpret_cast<const char *>(info->GetId()),
                                  static_cast<qsizetype>(info->GetIdSize()));
    return QStringLiteral("sony-usb:%1:%2:%3")
        .arg(static_cast<quint16>(info->GetUsbPid()), 4, 16, QLatin1Char('0'))
        .arg(info->GetIdType(), 8, 16, QLatin1Char('0'))
        .arg(QString::fromLatin1(bytes.toHex()));
}
} // namespace

class SonyWorker final : public QObject {
    Q_OBJECT
    enum class State { Idle, Connecting, Connected, Disconnecting, Waiting, StalledConnecting, StalledDisconnecting };
    enum class Event { Connected, Disconnected, Error, PropertyChanged, Warning };
    enum class BulbTimer { Unknown, Unsupported, Off, On };

    // Each SDK Connect gets a distinct callback identity. Retain callbacks until
    // SDK Release so a late notification cannot be mistaken for a new session.
    class Callback final : public SCRSDK::IDeviceCallback {
    public:
        Callback(SonyWorker *worker, quint64 generation) : worker_(worker), generation_(generation) {}
        void OnConnected(SCRSDK::DeviceConnectionVersioin) override { post(Event::Connected, 0); }
        void OnDisconnected(CrInt32u code) override { post(Event::Disconnected, code); }
        void OnError(CrInt32u code) override { post(Event::Error, code); }
        void OnWarning(CrInt32u code) override { post(Event::Warning, code); }
        void OnPropertyChanged() override { post(Event::PropertyChanged, 0); }
        void OnPropertyChangedCodes(CrInt32u, CrInt32u *) override { post(Event::PropertyChanged, 0); }
        void OnCompleteDownload(CrChar *filename, CrInt32u type) override
        {
            QMutexLocker lock(&mutex_);
            const auto path = sonyString(filename);
            QMetaObject::invokeMethod(worker_, [worker = worker_, generation = generation_, path, type] {
                worker->downloadCompleted(generation, path, type);
            }, Qt::QueuedConnection);
        }
        void barrier() { QMutexLocker lock(&mutex_); }
    private:
        void post(Event event, CrInt32u code)
        {
            QMutexLocker lock(&mutex_);
            QMetaObject::invokeMethod(worker_, [worker = worker_, generation = generation_, event, code] {
                worker->callback(generation, event, code);
            }, Qt::QueuedConnection);
        }
        SonyWorker *worker_;
        quint64 generation_;
        QMutex mutex_;
    };

public:
    SonyWorker(int retryMs, int connectionTimeoutMs, int disconnectTimeoutMs)
        : retryMs_(qMax(1, retryMs)), connectionTimeoutMs_(qMax(1, connectionTimeoutMs)),
          disconnectTimeoutMs_(qMax(1, disconnectTimeoutMs)), timer_(new QTimer(this)), propertyTimer_(new QTimer(this)), qualityRetryTimer_(new QTimer(this)), media_(new SonyMediaSession(this))
    {
        timer_->setSingleShot(true);
        connect(timer_, &QTimer::timeout, this, &SonyWorker::timeout);
        propertyTimer_->setSingleShot(true);
        connect(propertyTimer_, &QTimer::timeout, this, &SonyWorker::refreshProperties);
        qualityRetryTimer_->setSingleShot(true);
        connect(qualityRetryTimer_, &QTimer::timeout, this, &SonyWorker::refreshProperties);
        connect(media_, &SonyMediaSession::frameReady, this, [this](const QImage &image) {
            if (frameCount_++ == 0) emit diagnosticMessage(QStringLiteral("Live view source: %1 × %2 pixels.").arg(image.width()).arg(image.height()));
            if (frameTimer_.isValid() && frameTimer_.elapsed() >= 5000) {
                emit diagnosticMessage(QStringLiteral("Live view delivered %1 fps over %2 seconds (application polling target at most 10 fps).")
                    .arg(double(frameCount_) * 1000.0 / frameTimer_.elapsed(), 0, 'f', 1).arg(frameTimer_.elapsed() / 1000));
                frameTimer_.invalidate();
            }
            emit liveViewFrame(image);
        });
        connect(media_, &SonyMediaSession::capturedImageReady, this, &SonyWorker::capturedImage);
        connect(media_, &SonyMediaSession::fileTransferred, this, &SonyWorker::fileTransferred);
        connect(media_, &SonyMediaSession::verifiedTransfer, this, &SonyWorker::verifiedTransfer);
        connect(media_, &SonyMediaSession::shutterRequested, this, &SonyWorker::shutterRequested);
        connect(media_, &SonyMediaSession::captureStateChanged, this, &SonyWorker::captureStateChanged);
        connect(media_, &SonyMediaSession::captureStateChanged, this, [this](bool pending, const QString &) { capturePending_ = pending; });
        connect(media_, &SonyMediaSession::captureOutcome, this, &SonyWorker::captureOutcome);
        connect(media_, &SonyMediaSession::diagnosticMessage, this, &SonyWorker::diagnosticMessage);
        connect(media_, &SonyMediaSession::exposureProgress, this, &SonyWorker::exposureProgress);
        connect(media_, &SonyMediaSession::captureNeedsReset, this, [this] {
            if (state_ == State::Connected && !shuttingDown_) {
                emit errorOccurred(QStringLiteral("Capture outcome is unknown. Disconnecting to reset the camera session."));
                disconnectCamera();
            }
        }, Qt::QueuedConnection);
        connect(media_, &SonyMediaSession::errorOccurred, this, &SonyWorker::errorOccurred);
    }

    void discover()
    {
        if (state_ != State::Idle || shuttingDown_) {
            emit errorOccurred(QStringLiteral("Sony camera is busy; stop reconnection before searching."));
            emit operationBusyChanged(false);
            return;
        }
        if (!initialize()) { emit camerasDiscovered({}); emit operationBusyChanged(false); return; }
        const auto cameras = enumerate();
        emit camerasDiscovered(cameras);
        emit operationBusyChanged(false);
    }

    void connectCamera(const QString &id)
    {
        if (state_ != State::Idle || shuttingDown_) {
            emit errorOccurred(QStringLiteral("Sony connection is still being cleaned up; wait for the SDK or restart AstroSony."));
            emit operationBusyChanged(false);
            emit statusChanged(QStringLiteral("Waiting for Sony SDK cleanup."));
            return;
        }
        target_ = id;
        retrying_ = false;
        beginConnect();
    }

    void disconnectCamera()
    {
        if (deferredCapture_) {
            deferredCapture_ = false;
            emit captureOutcome(false);
            emit captureStateChanged(false, QStringLiteral("Capture cancelled before destination confirmation."));
        }
        wantsLiveView_ = false;
        media_->stopForDisconnect();
        const bool wasRetrying = retrying_;
        retrying_ = false;
        target_.clear();
        if (wasRetrying) emit reconnectionChanged(false);
        if (state_ == State::Waiting) {
            timer_->stop();
            lease_.release();
            transition(State::Idle);
            emit statusChanged(QStringLiteral("Reconnection cancelled."));
            emit operationBusyChanged(false);
            if (shuttingDown_) finishShutdown();
        } else if (state_ == State::Connecting || state_ == State::StalledConnecting) {
            cancelPending_ = true; // SDK forbids another Connect before its terminal callback.
            emit statusChanged(QStringLiteral("Connection cancelled; waiting for Sony SDK cleanup."));
            emit operationBusyChanged(false);
        } else if (state_ == State::Connected) {
            requestDisconnect();
        } else if (state_ == State::Disconnecting || state_ == State::StalledDisconnecting) {
            emit statusChanged(QStringLiteral("Reconnection cancelled; waiting for Sony SDK cleanup."));
            emit operationBusyChanged(false);
        } else if (state_ == State::Idle) {
            emit operationBusyChanged(false);
            if (shuttingDown_) finishShutdown();
        }
    }

    void shutdown()
    {
        shuttingDown_ = true;
        disconnectCamera();
        if (state_ == State::StalledConnecting || state_ == State::StalledDisconnecting ||
            state_ == State::Connecting || state_ == State::Disconnecting)
            timer_->start(disconnectTimeoutMs_);
    }

    void setProperty(const QString &id, const QString &value)
    {
        if (state_ != State::Connected || !handle_) {
            emit errorOccurred(QStringLiteral("Sony camera is not connected."));
            return;
        }
        if (capturePending_) {
            emit errorOccurred(QStringLiteral("Wait for the current capture to finish before changing camera settings."));
            return;
        }
        if (!pendingProperty_.isEmpty()) {
            emit errorOccurred(QStringLiteral("Wait for the previous Sony setting to be confirmed."));
            refreshProperties();
            return;
        }
        const PropertyDefinition *definition = nullptr;
        for (const auto &candidate : propertyDefinitions)
            if (id == QLatin1String(candidate.id) ||
                (id == QLatin1String("physicalStorageDestination") && candidate.kind == PropertyKind::StorageDestination)) { definition = &candidate; break; }
        if (!definition || definition->kind == PropertyKind::Battery) {
            emit errorOccurred(QStringLiteral("This Sony setting is not writable."));
            return;
        }

        // Camera only is an AstroSony transfer policy: the camera must record
        // to both destinations so a completed host transfer can synchronize
        // the next exposure. Never claim this mode until SDK readback agrees.
        const bool destinationRequest = id == QLatin1String("storageDestination") || id == QLatin1String("physicalStorageDestination");
        const bool temporaryRequest = id == QLatin1String("storageDestination") && value == QLatin1String("Camera only");
        const QString sdkValue = temporaryRequest ? QStringLiteral("Computer + Camera") : value;
        SCRSDK::CrDeviceProperty *properties = nullptr;
        CrInt32 count = 0;
        const auto result = SCRSDK::GetDeviceProperties(handle_, &properties, &count);
        emit diagnosticMessage(QStringLiteral("Sony GetDeviceProperties() before write returned %1").arg(sdkError(result)));
        bool sent = false;
        if (result == SCRSDK::CrError_None && properties && count >= 0) {
            for (CrInt32 i = 0; i < count; ++i) {
                auto &property = properties[i];
                if (property.GetCode() != definition->code || !property.IsGetEnableCurrentValue() || !property.IsSetEnableCurrentValue()) continue;
                const auto size = property.GetValueSize();
                const auto bytes = property.GetValues() && size <= 1048576
                    ? QByteArray(reinterpret_cast<const char *>(property.GetValues()), static_cast<qsizetype>(size)) : QByteArray();
                const auto values = SonyPropertyValues::decodeChoices(property.GetValueType(), bytes);
                const auto raw = SonyPropertyValues::findChoice(definition->kind, values, sdkValue);
                if (!raw) break;
                if (property.GetCurrentValue() == *raw) {
                    if (destinationRequest) temporaryOnly_ = temporaryRequest;
                    sent = true;
                    break;
                }
                const auto requested = *raw;
                property.SetCurrentValue(requested);
                const auto writeResult = SCRSDK::SetDeviceProperty(handle_, &property);
                emit diagnosticMessage(QStringLiteral("Sony SetDeviceProperty(%1) returned %2").arg(id, sdkError(writeResult)));
                if (writeResult != SCRSDK::CrError_None) {
                    emit errorOccurred(QStringLiteral("Sony %1 change failed (%2).").arg(QString::fromLatin1(definition->label), sdkError(writeResult)));
                } else {
                    pendingProperty_ = id;
                    pendingValue_ = requested;
                    if (destinationRequest) pendingTemporaryOnly_ = temporaryRequest;
                    pendingTimer_.start();
                    sent = true;
                }
                break;
            }
        }
        if (properties) {
            const auto release = SCRSDK::ReleaseDeviceProperties(handle_, properties);
            emit diagnosticMessage(QStringLiteral("Sony ReleaseDeviceProperties() returned %1").arg(sdkError(release)));
        }
        if (!sent) emit errorOccurred(QStringLiteral("Sony setting is unavailable, read-only, or no longer supports that value."));
        if (temporaryRequest && sent)
            emit diagnosticMessage(QStringLiteral("Camera only uses camera + computer recording and removes each verified temporary computer transfer."));
        // Never claim the request succeeded before a subsequent SDK readback.
        refreshProperties();
    }

    void startLiveView()
    {
        if (state_ != State::Connected || !handle_) {
            emit errorOccurred(QStringLiteral("Connect the Sony camera before starting live view."));
            return;
        }
        if (media_->bulbActive()) {
            emit errorOccurred(QStringLiteral("Live view cannot be started during a timed BULB exposure."));
            return;
        }
        wantsLiveView_ = true;
        refreshProperties();
        emit diagnosticMessage(QStringLiteral("Live view quality: %1; available: %2; %3.")
            .arg(qualityCurrent_.isEmpty() ? QStringLiteral("unavailable") : qualityCurrent_,
                 qualityChoices_.isEmpty() ? QStringLiteral("not reported") : qualityChoices_.join(QStringLiteral(", ")),
                 qualityWritable_ ? QStringLiteral("writable") : QStringLiteral("read-only or unavailable")));
        frameCount_ = 0;
        frameTimer_.start();
        media_->startLiveView(handle_);
    }
    void stopLiveView() { wantsLiveView_ = false; qualityRetryTimer_->stop(); media_->stopLiveView(); }
    void acknowledgeLiveViewFrame() { media_->acknowledgeFrame(); }
    void captureToDirectory(const QString &directory, int bulbSeconds, CaptureFrameType frameType,
                            const QString &requiredShutter = {}, const QString &requiredFormat = {})
    {
        const auto reject = [this](const QString &message) { emit errorOccurred(message); emit captureOutcome(false); };
        if (capturePending_) {
            // A second request must never be reported as the in-flight capture's outcome.
            emit errorOccurred(QStringLiteral("Wait for the current capture to finish before starting another."));
            return;
        }
        // Settings can be changed on the camera itself without a timely callback.
        // Read immediately before capture so safety checks do not use stale values.
        if (state_ == State::Connected && handle_ && pendingProperty_.isEmpty()) refreshProperties();
        const bool handOff = !requiredShutter.isNull();
        if (handOff && (!hostTransferEnabled_ || temporaryOnly_ || !destinationKnown_ ||
                        !shutterKnown_ || shutterValue_ != requiredShutter || !fileTypeKnown_ ||
                        SonyPropertyValues::format(PropertyKind::FileType, fileType_) != requiredFormat ||
                        (requiredFormat != "RAW" && requiredFormat != "JPEG") ||
                        (exposureKnown_ && exposure_ != SCRSDK::CrExposure_M_Manual) ||
                        (driveKnown_ && drive_ != SCRSDK::CrDrive_Single) ||
                        (intervalKnown_ && interval_ != SCRSDK::CrIntervalRecMode_OFF))) {
            reject(QStringLiteral("Capture settings changed or unavailable. Check Manual mode, shutter, RAW/JPEG, single drive and PC transfer."));
            return;
        }
        // An already camera-only configured device can be encountered on
        // connection. Switch it to dual recording and wait for readback before
        // issuing any shutter command.
        if (state_ == State::Connected && destinationKnown_ && cardRequired_ && !hostTransferEnabled_ && pendingProperty_.isEmpty()) {
            deferredCapture_ = true;
            deferredDirectory_ = directory;
            deferredBulbSeconds_ = bulbSeconds;
            deferredFrameType_ = frameType;
            setProperty(QStringLiteral("storageDestination"), QStringLiteral("Camera only"));
            if (deferredCapture_ && pendingProperty_.isEmpty()) {
                deferredCapture_ = false;
                if (temporaryOnly_ && hostTransferEnabled_) captureToDirectory(directory, bulbSeconds, frameType);
                else reject(QStringLiteral("Camera only requires confirmed Computer + Camera recording for temporary transfer."));
            }
            return;
        }
        if (shutterBulb_) {
            emit diagnosticMessage(QStringLiteral("Timed BULB requested: %1 seconds").arg(bulbSeconds));
            const char *timerStatus = bulbTimer_ == BulbTimer::Unsupported ? "unsupported on ILCE-7M4" :
                                      bulbTimer_ == BulbTimer::Off ? "off" :
                                      bulbTimer_ == BulbTimer::On ? "on" : "unknown";
            emit diagnosticMessage(QStringLiteral("Timed BULB internal timer: %1").arg(QString::fromLatin1(timerStatus)));
        }
        if (state_ != State::Connected || !handle_) {
            reject(QStringLiteral("Connect the Sony camera before capture."));
        } else if (!pendingProperty_.isEmpty()) {
            reject(QStringLiteral("Wait for the camera setting to be confirmed before capture."));
        } else if (!shutterKnown_) {
            reject(QStringLiteral("Capture requires a confirmed shutter speed."));
        } else if (shutterBulb_ && (bulbSeconds < 1 || bulbSeconds > 86400)) {
            reject(QStringLiteral("BULB duration must be between 1 and 86400 seconds."));
        } else if (shutterBulb_ && bulbTimer_ == BulbTimer::On) {
            reject(QStringLiteral("The camera's internal BULB timer is enabled. Disable it in the camera menu before using AstroSony timed BULB."));
        } else if (shutterBulb_ && bulbTimer_ == BulbTimer::Unknown) {
            reject(QStringLiteral("The camera's internal BULB timer status is unavailable. Refresh the connection and check the camera settings before using timed BULB."));
        } else if (shutterBulb_ && exposureKnown_ && exposure_ != SCRSDK::CrExposure_M_Manual) {
            reject(QStringLiteral("Set the camera exposure mode to Manual (M) for timed BULB."));
        } else if (shutterBulb_ && shutterTypeKnown_ && shutterType_ != SCRSDK::CrShutterType_MechanicalShutter) {
            reject(QStringLiteral("Set the camera shutter type to Mechanical for timed BULB."));
        } else if (shutterBulb_ && silentKnown_ && silent_ != SCRSDK::CrSilentMode_Off) {
            reject(QStringLiteral("Turn off Silent Mode on the camera for timed BULB."));
        } else if (shutterBulb_ && driveKnown_ && drive_ != SCRSDK::CrDrive_Single) {
            reject(QStringLiteral("Set the camera drive mode to Single Shooting for timed BULB; self-timers and continuous modes cannot be timed accurately by AstroSony."));
        } else if (shutterBulb_ && intervalKnown_ && interval_ != SCRSDK::CrIntervalRecMode_OFF) {
            reject(QStringLiteral("Turn off the camera's interval shooting function before starting timed BULB."));
        } else if (!destinationKnown_) {
            reject(QStringLiteral("Camera save destination is unavailable. Check the camera connection and save settings."));
        } else if (cardRequired_ && !cardProblem_.isEmpty()) {
            reject(cardProblem_);
        } else if (cardRequired_ && driveKnown_ && drive_ != SCRSDK::CrDrive_Single) {
            reject(QStringLiteral("Set the camera drive mode to Single Shooting before a card capture, so each capture produces one completion event."));
        } else if (cardRequired_ && intervalKnown_ && interval_ != SCRSDK::CrIntervalRecMode_OFF) {
            reject(QStringLiteral("Turn off the camera's own interval shooting before a card capture."));
        } else {
            QStringList expected;
            if (fileTypeKnown_ && fileType_ == SCRSDK::CrFileType_Jpeg) expected = {QStringLiteral("jpg")};
            else if (fileTypeKnown_ && fileType_ == SCRSDK::CrFileType_Raw) expected = {QStringLiteral("arw")};
            else if (fileTypeKnown_ && fileType_ == SCRSDK::CrFileType_RawJpeg && rawSaveKnown_) {
                if (rawSave_ == SCRSDK::CrPropertyRAWJPCSaveImage_RAWAndJPEG) expected = {QStringLiteral("arw"), QStringLiteral("jpg")};
                else if (rawSave_ == SCRSDK::CrPropertyRAWJPCSaveImage_JPEGOnly) expected = {QStringLiteral("jpg")};
                else if (rawSave_ == SCRSDK::CrPropertyRAWJPCSaveImage_RAWOnly) expected = {QStringLiteral("arw")};
            }
            if (hostTransferEnabled_ && expected.isEmpty()) {
                reject(QStringLiteral("Capture requires a confirmed JPEG or RAW transfer format; check the camera's file format and PC save settings."));
                return;
            }
            if (shutterBulb_) {
                if (!exposureKnown_ || !shutterTypeKnown_ || !driveKnown_ || !silentKnown_ || !intervalKnown_)
                    emit diagnosticMessage(QStringLiteral("Some BULB prerequisites were not reported by the SDK. Verify Manual (M), Mechanical shutter, Single Shooting, Silent Mode off and camera interval shooting off."));
                if (!longExposureNrKnown_)
                    emit diagnosticMessage(QStringLiteral("Long-exposure noise reduction status unavailable; check the camera menu. If enabled, transfer may be delayed."));
            }
            media_->capture(handle_, directory, expected, shutterBulb_ ? qint64(bulbSeconds) * 1000 : shutterExposureMs_, shutterBulb_, temporaryOnly_, cardRequired_, frameType, handOff);
        }
    }
    void cancelExposure() {
        if (deferredCapture_) {
            deferredCapture_ = false;
            emit captureOutcome(false);
            emit captureStateChanged(false, QStringLiteral("Capture cancelled before destination confirmation."));
            return;
        }
        media_->cancelCapture();
    }

signals:
    void camerasDiscovered(const QList<AstroSony::CameraInfo> &cameras);
    void connectionChanged(bool connected);
    void propertiesChanged(const QList<AstroSony::CameraProperty> &properties);
    void liveViewFrame(const QImage &image);
    void capturedImage(const QImage &image, const QString &filename);
    void fileTransferred(const QString &filename);
    void verifiedTransfer(const QString &filename);
    void shutterRequested(qint64 utcMs);
    void captureStateChanged(bool pending, const QString &message);
    void captureOutcome(bool success);
    void exposureProgress(qint64 elapsedMs, qint64 remainingMs);
    void errorOccurred(const QString &message);
    void operationBusyChanged(bool busy);
    void reconnectionChanged(bool active);
    void statusChanged(const QString &message);
    void diagnosticMessage(const QString &message);
    void shutdownDeferred();

private:
    void refreshProperties()
    {
        if (state_ != State::Connected || !handle_) return;
        if (media_->bulbActive()) { propertyTimer_->start(500); return; }
        shutterKnown_ = false;
        bulbTimer_ = BulbTimer::Unknown;
        exposureKnown_ = shutterTypeKnown_ = driveKnown_ = longExposureNrKnown_ = silentKnown_ = intervalKnown_ = false;
        hostTransferEnabled_ = false;
        destinationKnown_ = cardRequired_ = false;
        cardProblem_.clear();
        qualityWritable_ = false;
        qualityCurrent_.clear();
        qualityChoices_.clear();
        fileTypeKnown_ = rawSaveKnown_ = false;
        SCRSDK::CrDeviceProperty *properties = nullptr;
        CrInt32 count = 0;
        const auto result = SCRSDK::GetDeviceProperties(handle_, &properties, &count);
        emit diagnosticMessage(QStringLiteral("Sony GetDeviceProperties() returned %1").arg(sdkError(result)));
        QList<CameraProperty> updated;
        bool confirmed = false;
        if (result == SCRSDK::CrError_None && properties && count >= 0) {
            bool timerPresent = false;
            quint64 cardStatus[2] = {}, cardRemaining[2] = {};
            bool cardStatusKnown[2] = {}, cardRemainingKnown[2] = {};
            quint64 recordingMedia = 0;
            for (CrInt32 i = 0; i < count; ++i) {
                const auto &p = properties[i];
                if (p.GetCode() == SCRSDK::CrDeviceProperty_BulbTimerSetting) {
                    timerPresent = true;
                    if (!p.IsGetEnableCurrentValue()) {
                        emit diagnosticMessage(QStringLiteral("BULB timer property present but temporarily unreadable."));
                    } else {
                        const auto value = p.GetCurrentValue();
                        emit diagnosticMessage(QStringLiteral("BULB timer property value: %1 (%2)").arg(value).arg(value == SCRSDK::CrBulbTimerSetting_Off ? QStringLiteral("off") : value == SCRSDK::CrBulbTimerSetting_On ? QStringLiteral("on") : QStringLiteral("unknown")));
                        if (value == SCRSDK::CrBulbTimerSetting_Off) bulbTimer_ = BulbTimer::Off;
                        else if (value == SCRSDK::CrBulbTimerSetting_On) bulbTimer_ = BulbTimer::On;
                    }
                    continue;
                }
                if (!p.IsGetEnableCurrentValue()) continue;
                if (p.GetCode() == SCRSDK::CrDeviceProperty_ShutterSpeed) {
                    const auto raw = p.GetCurrentValue();
                    shutterBulb_ = raw == 0;
                    shutterValue_ = SonyPropertyValues::format(PropertyKind::Shutter, raw);
                    shutterKnown_ = raw <= 0xffffffffu && raw != 0xffffffffu &&
                                    (shutterBulb_ || ((raw >> 16) != 0 && (raw & 0xffffu) != 0));
                    if (shutterKnown_ && !shutterBulb_) {
                        const auto numerator = raw >> 16;
                        const auto denominator = raw & 0xffffu;
                        shutterExposureMs_ = static_cast<qint64>((numerator * 1000u + denominator - 1) / denominator);
                    }
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_ExposureProgramMode) {
                    exposureKnown_ = true; exposure_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_ShutterType) {
                    shutterTypeKnown_ = true; shutterType_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_DriveMode) {
                    driveKnown_ = true; drive_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_SilentMode) {
                    silentKnown_ = true; silent_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_Interval_Rec_Mode) {
                    intervalKnown_ = true; interval_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_LongExposureNR) {
                    longExposureNrKnown_ = true;
                    emit diagnosticMessage(QStringLiteral("Long-exposure noise reduction property value: %1%2").arg(p.GetCurrentValue()).arg(p.GetCurrentValue() == SCRSDK::CrLongExposureNR_On ? QStringLiteral(" (enabled; transfer may be delayed)") : QString()));
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_StillImageStoreDestination) {
                    const auto destination = p.GetCurrentValue();
                    if ((pendingProperty_ == QLatin1String("storageDestination") || pendingProperty_ == QLatin1String("physicalStorageDestination")) && destination == pendingValue_)
                        temporaryOnly_ = pendingTemporaryOnly_;
                    else if (pendingProperty_ != QLatin1String("storageDestination") && pendingProperty_ != QLatin1String("physicalStorageDestination") && destination != SCRSDK::CrStillImageStoreDestination_HostPCAndMemoryCard)
                        temporaryOnly_ = false;
                    destinationKnown_ = destination >= SCRSDK::CrStillImageStoreDestination_HostPC &&
                                        destination <= SCRSDK::CrStillImageStoreDestination_HostPCAndMemoryCard;
                    hostTransferEnabled_ = destination == SCRSDK::CrStillImageStoreDestination_HostPC ||
                                           destination == SCRSDK::CrStillImageStoreDestination_HostPCAndMemoryCard;
                    cardRequired_ = destination == SCRSDK::CrStillImageStoreDestination_MemoryCard ||
                                    destination == SCRSDK::CrStillImageStoreDestination_HostPCAndMemoryCard;
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_RecordingMedia) {
                    recordingMedia = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_Status || p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT2_Status) {
                    const int index = p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_Status ? 0 : 1;
                    cardStatusKnown[index] = true; cardStatus[index] = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_RemainingNumber || p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT2_RemainingNumber) {
                    const int index = p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_RemainingNumber ? 0 : 1;
                    cardRemainingKnown[index] = true; cardRemaining[index] = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_FileType) {
                    fileTypeKnown_ = true; fileType_ = p.GetCurrentValue();
                } else if (p.GetCode() == SCRSDK::CrDeviceProperty_RAW_J_PC_Save_Image) {
                    rawSaveKnown_ = true; rawSave_ = p.GetCurrentValue();
                }
            }
            // Validate only a slot explicitly selected by the camera. Sort and
            // simultaneous recording require camera-specific policy; let the
            // camera report failure instead of guessing which slot it will use.
            const int activeSlot = recordingMedia == SCRSDK::CrRecordingMedia_Slot1 ? 0 :
                                   recordingMedia == SCRSDK::CrRecordingMedia_Slot2 ? 1 : -1;
            if (activeSlot >= 0 && cardStatusKnown[activeSlot] && cardStatus[activeSlot] != SCRSDK::CrSlotStatus_OK)
                cardProblem_ = QStringLiteral("Camera card slot %1 is unavailable, locked, or has an error. Check the card and camera display.").arg(activeSlot + 1);
            else if (activeSlot >= 0 && cardRemainingKnown[activeSlot] && cardRemaining[activeSlot] == 0)
                cardProblem_ = QStringLiteral("Camera card slot %1 reports no remaining shots. Replace the card or free space.").arg(activeSlot + 1);
            if (!timerPresent && model_.compare(QStringLiteral("ILCE-7M4"), Qt::CaseInsensitive) == 0) {
                // Sony SDK 2.02 Device Property List: this model does not implement
                // BulbTimerSetting. A failed/unreadable read is never treated as absence.
                bulbTimer_ = BulbTimer::Unsupported;
                emit diagnosticMessage(QStringLiteral("BULB timer property absent; SDK 2.02 lists ILCE-7M4 internal timer as unsupported."));
            } else if (!timerPresent) {
                emit diagnosticMessage(QStringLiteral("BULB timer property absent; support for this camera model is unknown."));
            }
            for (const auto &definition : propertyDefinitions) {
                for (CrInt32 i = 0; i < count; ++i) {
                    const auto &property = properties[i];
                    if (property.GetCode() != definition.code || !property.IsGetEnableCurrentValue()) continue;
                    const auto size = property.GetValueSize();
                    const auto bytes = property.GetValues() && size <= 1048576
                        ? QByteArray(reinterpret_cast<const char *>(property.GetValues()), static_cast<qsizetype>(size)) : QByteArray();
                    const auto values = SonyPropertyValues::decodeChoices(property.GetValueType(), bytes);
                    QStringList choices;
                    for (auto raw : values) {
                        const auto display = SonyPropertyValues::format(definition.kind, raw);
                        if (display != QStringLiteral("Unavailable") && !display.startsWith(QStringLiteral("Unknown (")) &&
                            SonyPropertyValues::findChoice(definition.kind, values, display) && !choices.contains(display)) choices.append(display);
                    }
                    if (definition.kind == PropertyKind::StorageDestination && choices.contains(QStringLiteral("Computer + Camera"))
                        && !choices.contains(QStringLiteral("Camera only"))) choices.append(QStringLiteral("Camera only"));
                    const QString id = QString::fromLatin1(definition.id);
                    const bool writable = definition.kind != PropertyKind::Battery && property.IsSetEnableCurrentValue() && !choices.isEmpty();
                    if (definition.kind == PropertyKind::LiveViewQuality) {
                        qualityCurrent_ = SonyPropertyValues::format(definition.kind, property.GetCurrentValue());
                        qualityChoices_ = choices;
                        qualityWritable_ = writable;
                        if (id == pendingProperty_ && property.GetCurrentValue() == pendingValue_) confirmed = true;
                        break; // Quality is automatic and is not exposed as a control.
                    }
                    const QString current = definition.kind == PropertyKind::StorageDestination && temporaryOnly_
                        ? QStringLiteral("Camera only") : SonyPropertyValues::format(definition.kind, property.GetCurrentValue());
                    updated.append({id, QString::fromLatin1(definition.label), current, choices, writable});
                    if (id == pendingProperty_ && property.GetCurrentValue() == pendingValue_) confirmed = true;
                    if (definition.kind == PropertyKind::StorageDestination) {
                        updated.append({QStringLiteral("physicalStorageDestination"), QStringLiteral("Camera recording destination"),
                                        SonyPropertyValues::format(definition.kind, property.GetCurrentValue()), choices, writable});
                        if (pendingProperty_ == QLatin1String("physicalStorageDestination") && property.GetCurrentValue() == pendingValue_) confirmed = true;
                    }
                    break;
                }
            }
            emit propertiesChanged(updated);
        } else if (result != SCRSDK::CrError_None) {
            emit diagnosticMessage(QStringLiteral("BULB timer availability unknown: Sony property read failed."));
            emit propertiesChanged({});
            emit errorOccurred(QStringLiteral("Sony camera settings could not be read (%1).").arg(sdkError(result)));
        } else {
            emit diagnosticMessage(QStringLiteral("BULB timer availability unknown: Sony property read returned no properties."));
            emit propertiesChanged(updated);
        }
        if (properties) {
            const auto release = SCRSDK::ReleaseDeviceProperties(handle_, properties);
            emit diagnosticMessage(QStringLiteral("Sony ReleaseDeviceProperties() returned %1").arg(sdkError(release)));
        }
        if (!pendingProperty_.isEmpty()) {
            if (confirmed) {
                emit diagnosticMessage(QStringLiteral("Sony setting %1 confirmed by readback.").arg(pendingProperty_));
                pendingProperty_.clear();
                if (deferredCapture_) {
                    deferredCapture_ = false;
                    const auto directory = deferredDirectory_;
                    const auto seconds = deferredBulbSeconds_;
                    const auto frameType = deferredFrameType_;
                    QTimer::singleShot(0, this, [this, directory, seconds, frameType] { captureToDirectory(directory, seconds, frameType); });
                }
            } else if (pendingTimer_.hasExpired(3000)) {
                emit errorOccurred(QStringLiteral("Sony did not confirm the %1 setting; the displayed value is the last camera readback.").arg(pendingProperty_));
                pendingProperty_.clear();
                if (deferredCapture_) { deferredCapture_ = false; emit captureOutcome(false); }
            } else propertyTimer_->start(500);
        }
        scheduleLiveViewQuality();
    }

    void scheduleLiveViewQuality()
    {
        if (!wantsLiveView_ || state_ != State::Connected || !handle_ || shuttingDown_) return;
        if (capturePending_ || !pendingProperty_.isEmpty() || qualityCurrent_.isEmpty()) {
            if (!qualityRetryTimer_->isActive()) qualityRetryTimer_->start(5000);
            return;
        }
        if (!qualityWritable_ || !qualityChoices_.contains(QStringLiteral("High")) || qualityCurrent_ == QLatin1String("High")) {
            qualityRetryTimer_->stop();
            return;
        }
        if (qualityRequestScheduled_) return;
        const auto elapsed = qualityAttemptClock_.isValid() ? qualityAttemptClock_.elapsed() : 5000;
        if (elapsed < 5000) {
            if (!qualityRetryTimer_->isActive()) qualityRetryTimer_->start(int(5000 - elapsed));
            return;
        }
        qualityRequestScheduled_ = true;
        QTimer::singleShot(0, this, [this] {
            qualityRequestScheduled_ = false;
            if (!wantsLiveView_ || state_ != State::Connected || capturePending_ || !pendingProperty_.isEmpty()) return;
            qualityAttemptClock_.start();
            setProperty(QStringLiteral("liveViewQuality"), QStringLiteral("High"));
        });
    }
    void transition(State next)
    {
        static const char *names[] = {"idle", "connecting", "connected", "disconnecting", "waiting", "connection timed out", "disconnect timed out"};
        emit diagnosticMessage(QStringLiteral("Sony state: %1 -> %2").arg(QString::fromLatin1(names[int(state_)]), QString::fromLatin1(names[int(next)])));
        state_ = next;
    }
    bool initialize()
    {
        if (initialized_) return true;
        bool expected = false;
        if (!sdkInUse.compare_exchange_strong(expected, true)) {
            emit errorOccurred(QStringLiteral("Sony SDK is already in use or still shutting down."));
            return false;
        }
        initialized_ = SCRSDK::Init();
        emit diagnosticMessage(QStringLiteral("Sony Init() returned %1").arg(initialized_ ? QStringLiteral("true") : QStringLiteral("false")));
        if (!initialized_) {
            sdkInUse = false;
            emit errorOccurred(QStringLiteral("Sony SDK initialization failed. Check the SDK runtime and USB driver."));
        }
        return initialized_;
    }
    void releaseEnumeration()
    {
        if (enumeration_) { enumeration_->Release(); enumeration_ = nullptr; }
    }
    QList<CameraInfo> enumerate()
    {
        releaseEnumeration();
        const auto error = SCRSDK::EnumCameraObjects(&enumeration_, 3);
        emit diagnosticMessage(QStringLiteral("Sony EnumCameraObjects() returned %1").arg(sdkError(error)));
        QList<CameraInfo> cameras;
        if (error != SCRSDK::CrError_None) {
            emit errorOccurred(QStringLiteral("Sony USB discovery failed (%1).").arg(sdkError(error)));
            releaseEnumeration();
            return cameras;
        }
        if (enumeration_) for (CrInt32u i = 0; i < enumeration_->GetCount(); ++i) {
            const auto *info = enumeration_->GetCameraObjectInfo(i);
            if (!info || sonyString(info->GetConnectionTypeName()).compare(QStringLiteral("USB"), Qt::CaseInsensitive) != 0) continue;
            const auto id = cameraId(info);
            if (id.isEmpty()) continue;
            auto model = sonyString(info->GetModel());
            if (model.isEmpty()) model = sonyString(info->GetName());
            if (model.isEmpty()) model = QStringLiteral("Sony camera");
            cameras.append({id, model + QStringLiteral(" (Sony USB)"), false});
        }
        return cameras;
    }
    const SCRSDK::ICrCameraObjectInfo *selected() const
    {
        const SCRSDK::ICrCameraObjectInfo *match = nullptr;
        if (enumeration_) for (CrInt32u i = 0; i < enumeration_->GetCount(); ++i) {
            const auto *info = enumeration_->GetCameraObjectInfo(i);
            if (info && sonyString(info->GetConnectionTypeName()).compare(QStringLiteral("USB"), Qt::CaseInsensitive) == 0 && cameraId(info) == target_) {
                if (match) return nullptr; // Never guess between identical identifiers.
                match = info;
            }
        }
        return match;
    }
    void beginConnect()
    {
        const auto *info = selected();
        if (!info) {
            if (retrying_) {
                emit diagnosticMessage(QStringLiteral("Sony reconnect refused: camera identifier is ambiguous or no longer available."));
                scheduleRetry(QStringLiteral("Waiting: Sony camera identifier is ambiguous or unavailable."));
                return;
            }
            emit errorOccurred(QStringLiteral("The selected Sony camera is no longer in the discovery list. Search again."));
            target_.clear();
            emit operationBusyChanged(false);
            emit statusChanged(QStringLiteral("Sony camera unavailable or its identifier is ambiguous."));
            return;
        }
        const QString conflict = lease_.acquire(target_);
        if (!conflict.isEmpty()) {
            target_.clear();
            emit errorOccurred(conflict);
            emit operationBusyChanged(false);
            emit statusChanged(conflict);
            return;
        }
        model_ = sonyString(info->GetModel()).trimmed();
        cancelPending_ = false;
        auto cb = std::make_unique<Callback>(this, ++generation_);
        activeCallback_ = cb.get();
        callbacks_.push_back(std::move(cb));
        transition(State::Connecting);
        timer_->start(connectionTimeoutMs_);
        // SDK retry is disabled: only this worker performs rediscovery/retry.
        const auto error = SCRSDK::Connect(const_cast<SCRSDK::ICrCameraObjectInfo *>(info), activeCallback_, &handle_,
                                            SCRSDK::CrSdkControlMode_Remote, SCRSDK::CrReconnecting_OFF);
        emit diagnosticMessage(QStringLiteral("Sony Connect() returned %1").arg(sdkError(error)));
        if (error != SCRSDK::CrError_None) {
            timer_->stop();
            emit errorOccurred(QStringLiteral("Sony connection request failed (%1).").arg(sdkError(error)));
            releaseDevice();
            afterAttempt();
        }
    }
    void requestDisconnect()
    {
        media_->stopForDisconnect();
        if (!handle_) { transition(State::Idle); afterAttempt(); return; }
        transition(State::Disconnecting);
        timer_->start(disconnectTimeoutMs_);
        const auto error = SCRSDK::Disconnect(handle_);
        emit diagnosticMessage(QStringLiteral("Sony Disconnect() returned %1").arg(sdkError(error)));
        if (error != SCRSDK::CrError_None) {
            timer_->stop();
            transition(State::StalledDisconnecting);
            emit errorOccurred(QStringLiteral("Sony disconnect failed (%1); waiting for SDK cleanup. Restart AstroSony if it does not finish.").arg(sdkError(error)));
            emit operationBusyChanged(false);
            emit statusChanged(QStringLiteral("Waiting for Sony SDK cleanup."));
        }
    }
    void releaseDevice()
    {
        // Invalidate queued notifications before ReleaseDevice can trigger more.
        ++generation_;
        if (activeCallback_) activeCallback_->barrier();
        activeCallback_ = nullptr;
        if (!handle_) return;
        const auto error = SCRSDK::ReleaseDevice(handle_);
        emit diagnosticMessage(QStringLiteral("Sony ReleaseDevice() returned %1").arg(sdkError(error)));
        // Sony documents that the handle is invalidated by the call.
        handle_ = 0;
        if (error != SCRSDK::CrError_None) emit errorOccurred(QStringLiteral("Sony device cleanup failed (%1).").arg(sdkError(error)));
    }
    void afterAttempt()
    {
        const bool connectionFailed = state_ == State::Connecting || state_ == State::StalledConnecting;
        if (!retrying_) lease_.release();
        transition(State::Idle);
        if (shuttingDown_) finishShutdown();
        else if (retrying_) scheduleRetry();
        else {
            emit operationBusyChanged(false);
            emit statusChanged(cancelPending_ ? QStringLiteral("Sony connection cancelled.") :
                               connectionFailed ? QStringLiteral("Sony connection failed.") : QStringLiteral("Sony camera disconnected."));
        }
    }
    void scheduleRetry(const QString &message = QStringLiteral("Waiting for the same Sony camera to reconnect..."))
    {
        transition(State::Waiting);
        emit statusChanged(message);
        timer_->start(retryMs_);
    }
    void timeout()
    {
        if (state_ == State::Waiting) {
            const auto cameras = enumerate();
            bool found = false;
            for (const auto &camera : cameras) if (camera.id == target_) { found = true; break; }
            if (found) { emit statusChanged(QStringLiteral("Reconnecting to Sony camera...")); beginConnect(); }
            else scheduleRetry();
        } else if (state_ == State::Connecting) {
            transition(State::StalledConnecting);
            cancelPending_ = true;
            emit errorOccurred(QStringLiteral("Sony connection timed out; waiting for the SDK to finish. Restart AstroSony if it does not recover."));
            emit statusChanged(QStringLiteral("Sony SDK connection timed out."));
            emit operationBusyChanged(false);
            if (shuttingDown_) emit shutdownDeferred();
        } else if (state_ == State::Disconnecting) {
            transition(State::StalledDisconnecting);
            emit errorOccurred(QStringLiteral("Sony disconnect timed out; waiting for SDK cleanup. Restart AstroSony if it does not finish."));
            emit statusChanged(QStringLiteral("Waiting for Sony SDK cleanup."));
            emit operationBusyChanged(false);
            if (shuttingDown_) emit shutdownDeferred();
        } else if (shuttingDown_ && (state_ == State::StalledConnecting || state_ == State::StalledDisconnecting)) {
            emit shutdownDeferred();
        }
    }
    void callback(quint64 generation, Event event, CrInt32u code)
    {
        const auto name = event == Event::Connected ? QStringLiteral("OnConnected") : event == Event::Disconnected ? QStringLiteral("OnDisconnected") : event == Event::Error ? QStringLiteral("OnError") : event == Event::Warning ? QStringLiteral("OnWarning") : QStringLiteral("OnPropertyChanged");
        emit diagnosticMessage(QStringLiteral("Sony %1: %2 (generation %3%4)").arg(name, sdkError(code)).arg(generation).arg(generation == generation_ ? QString() : QStringLiteral(", stale")));
        if (generation != generation_) return;
        if (event == Event::Connected && (state_ == State::Connecting || state_ == State::StalledConnecting)) {
            timer_->stop();
            if (cancelPending_ || shuttingDown_) { requestDisconnect(); return; }
            transition(State::Connected);
            if (retrying_) { retrying_ = false; emit reconnectionChanged(false); }
            publishedConnected_ = true;
            emit connectionChanged(true);
            refreshProperties();
            if (wantsLiveView_) startLiveView();
            emit statusChanged(QStringLiteral("Sony camera connected."));
            emit operationBusyChanged(false);
        } else if (event == Event::Disconnected) {
            // Sony explicitly requires OnConnected or OnError to terminate a
            // Connect request. An early OnDisconnected cannot replace either.
            if (state_ != State::Connected && state_ != State::Disconnecting && state_ != State::StalledDisconnecting) return;
            timer_->stop();
            const bool unexpected = state_ == State::Connected;
            if (unexpected && !shuttingDown_ && !target_.isEmpty()) {
                retrying_ = true;
                emit reconnectionChanged(true);
                emit statusChanged(QStringLiteral("Sony camera disconnected. Waiting to reconnect..."));
            }
            propertyTimer_->stop();
            pendingProperty_.clear();
            if (deferredCapture_) { deferredCapture_ = false; emit captureOutcome(false); }
            media_->stopForDisconnect();
            shutterKnown_ = hostTransferEnabled_ = false;
            emit propertiesChanged({});
            if (publishedConnected_) { publishedConnected_ = false; emit connectionChanged(false); }
            releaseDevice();
            afterAttempt();
        } else if (event == Event::Error) {
            emit errorOccurred(QStringLiteral("Sony camera error (%1).").arg(sdkError(code)));
            if (state_ == State::Connecting || state_ == State::StalledConnecting) {
                timer_->stop();
                releaseDevice();
                afterAttempt();
            } else if (state_ == State::Connected && code == SCRSDK::CrError_Connect_Disconnected) {
                if (!shuttingDown_ && !target_.isEmpty()) { retrying_ = true; emit reconnectionChanged(true); }
                transition(State::Disconnecting);
                propertyTimer_->stop();
                pendingProperty_.clear();
                if (deferredCapture_) { deferredCapture_ = false; emit captureOutcome(false); }
                media_->stopForDisconnect();
                shutterKnown_ = hostTransferEnabled_ = false;
                emit propertiesChanged({});
                if (publishedConnected_) { publishedConnected_ = false; emit connectionChanged(false); }
                emit statusChanged(QStringLiteral("Sony camera disconnected. Waiting for SDK cleanup..."));
                timer_->start(disconnectTimeoutMs_);
            }
        } else if (event == Event::Warning && state_ == State::Connected) {
            if (code == SCRSDK::CrNotify_Captured_Event) {
                emit diagnosticMessage(QStringLiteral("Sony CrNotify_Captured_Event: camera reports captured image."));
                media_->cameraCaptureCompleted();
            } else if (code == SCRSDK::CrWarning_File_StorageFull) {
                media_->cameraStorageError();
            }
        } else if (event == Event::PropertyChanged && state_ == State::Connected) {
            if (!propertyTimer_->isActive() || propertyTimer_->remainingTime() > 50) propertyTimer_->start(50);
        }
    }
    void downloadCompleted(quint64 generation, const QString &path, CrInt32u type)
    {
        emit diagnosticMessage(QStringLiteral("Sony OnCompleteDownload (generation %1%2)").arg(generation).arg(generation == generation_ ? QString() : QStringLiteral(", stale")));
        if (generation == generation_ && state_ == State::Connected) media_->transferCompleted(path, type);
    }
    void finishShutdown()
    {
        if (state_ != State::Idle || handle_) return;
        releaseEnumeration();
        if (initialized_) {
            const bool ok = SCRSDK::Release();
            emit diagnosticMessage(QStringLiteral("Sony Release() returned %1").arg(ok ? QStringLiteral("true") : QStringLiteral("false")));
            if (!ok) { emit errorOccurred(QStringLiteral("Sony SDK cleanup failed; SDK resources remain reserved.")); return; }
            initialized_ = false;
            sdkInUse = false;
        }
        QThread::currentThread()->quit();
    }
    SCRSDK::ICrEnumCameraObjectInfo *enumeration_ = nullptr;
    SCRSDK::CrDeviceHandle handle_ = 0;
    std::vector<std::unique_ptr<Callback>> callbacks_;
    Callback *activeCallback_ = nullptr;
    quint64 generation_ = 0;
    SonyLease lease_;
    QString target_;
    State state_ = State::Idle;
    bool initialized_ = false;
    bool retrying_ = false;
    bool publishedConnected_ = false;
    bool cancelPending_ = false;
    bool shuttingDown_ = false;
    int retryMs_;
    int connectionTimeoutMs_;
    int disconnectTimeoutMs_;
    QTimer *timer_;
    QTimer *propertyTimer_;
    QTimer *qualityRetryTimer_;
    SonyMediaSession *media_;
    bool wantsLiveView_ = false;
    bool shutterKnown_ = false;
    bool shutterBulb_ = false;
    BulbTimer bulbTimer_ = BulbTimer::Unknown;
    QString model_;
    bool exposureKnown_ = false, shutterTypeKnown_ = false, driveKnown_ = false, longExposureNrKnown_ = false, silentKnown_ = false, intervalKnown_ = false;
    quint64 exposure_ = 0, shutterType_ = 0, drive_ = 0, silent_ = 0, interval_ = 0;
    qint64 shutterExposureMs_ = 0;
    QString shutterValue_;
    bool hostTransferEnabled_ = false;
    bool destinationKnown_ = false, cardRequired_ = false;
    bool temporaryOnly_ = false, pendingTemporaryOnly_ = false;
    bool deferredCapture_ = false;
    QString deferredDirectory_;
    int deferredBulbSeconds_ = 0;
    CaptureFrameType deferredFrameType_ = CaptureFrameType::Light;
    QString cardProblem_;
    bool qualityWritable_ = false, qualityRequestScheduled_ = false;
    QElapsedTimer qualityAttemptClock_;
    QString qualityCurrent_;
    QStringList qualityChoices_;
    QElapsedTimer frameTimer_;
    int frameCount_ = 0;
    bool fileTypeKnown_ = false;
    bool rawSaveKnown_ = false;
    quint64 fileType_ = 0;
    quint64 rawSave_ = 0;
    QString pendingProperty_;
    quint64 pendingValue_ = 0;
    QElapsedTimer pendingTimer_;
    bool capturePending_ = false;
};

SonyCamera::SonyCamera(QObject *parent, int retryMs, int connectionTimeoutMs, int disconnectTimeoutMs)
    : CameraBackend(parent), thread_(new QThread), worker_(new SonyWorker(retryMs, connectionTimeoutMs, disconnectTimeoutMs))
{
    qRegisterMetaType<QList<AstroSony::CameraInfo>>();
    qRegisterMetaType<QList<AstroSony::CameraProperty>>();
    worker_->moveToThread(thread_);
    connect(worker_, &SonyWorker::camerasDiscovered, this, &CameraBackend::camerasDiscovered);
    connect(worker_, &SonyWorker::connectionChanged, this, &CameraBackend::connectionChanged);
    connect(worker_, &SonyWorker::propertiesChanged, this, &CameraBackend::propertiesChanged);
    connect(worker_, &SonyWorker::liveViewFrame, this, &SonyCamera::liveViewFrame);
    connect(worker_, &SonyWorker::capturedImage, this, &SonyCamera::capturedImage);
    connect(worker_, &SonyWorker::fileTransferred, this, &SonyCamera::fileTransferred);
    connect(worker_, &SonyWorker::verifiedTransfer, this, &SonyCamera::verifiedTransfer);
    connect(worker_, &SonyWorker::shutterRequested, this, &SonyCamera::shutterRequested);
    connect(worker_, &SonyWorker::captureStateChanged, this, &SonyCamera::captureStateChanged);
    connect(worker_, &SonyWorker::captureOutcome, this, &SonyCamera::captureOutcome);
    connect(worker_, &SonyWorker::exposureProgress, this, &SonyCamera::exposureProgress);
    connect(worker_, &SonyWorker::errorOccurred, this, &CameraBackend::errorOccurred);
    connect(worker_, &SonyWorker::operationBusyChanged, this, &SonyCamera::operationBusyChanged);
    connect(worker_, &SonyWorker::reconnectionChanged, this, &SonyCamera::reconnectionChanged);
    connect(worker_, &SonyWorker::statusChanged, this, &SonyCamera::statusChanged);
    connect(worker_, &SonyWorker::diagnosticMessage, this, &SonyCamera::diagnosticMessage);
    connect(worker_, &SonyWorker::shutdownDeferred, this, &SonyCamera::shutdownDeferred);
    connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(thread_, &QThread::finished, this, &SonyCamera::shutdownFinished);
    thread_->start();
}
SonyCamera::~SonyCamera()
{
    if (!shutdownRequested_ && thread_->isRunning()) QMetaObject::invokeMethod(worker_, &SonyWorker::shutdown, Qt::QueuedConnection);
    if (!thread_->wait(2000)) {
        qWarning() << "Sony SDK has not confirmed disconnection; retaining worker until callback or process exit";
        connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    } else delete thread_;
}
void SonyCamera::beginShutdown() { if (shutdownRequested_) return; shutdownRequested_ = true; emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, &SonyWorker::shutdown, Qt::QueuedConnection); }
void SonyCamera::discover() { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, &SonyWorker::discover, Qt::QueuedConnection); }
void SonyCamera::connectCamera(const QString &id) { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, [worker = worker_, id] { worker->connectCamera(id); }, Qt::QueuedConnection); }
void SonyCamera::disconnectCamera() { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, &SonyWorker::disconnectCamera, Qt::QueuedConnection); }
void SonyCamera::setProperty(const QString &id, const QString &value) { QMetaObject::invokeMethod(worker_, [worker = worker_, id, value] { worker->setProperty(id, value); }, Qt::QueuedConnection); }
void SonyCamera::startLiveView() { QMetaObject::invokeMethod(worker_, &SonyWorker::startLiveView, Qt::QueuedConnection); }
void SonyCamera::stopLiveView() { QMetaObject::invokeMethod(worker_, &SonyWorker::stopLiveView, Qt::QueuedConnection); }
void SonyCamera::acknowledgeLiveViewFrame() { QMetaObject::invokeMethod(worker_, &SonyWorker::acknowledgeLiveViewFrame, Qt::QueuedConnection); }
void SonyCamera::captureToDirectory(const QString &directory, int bulbSeconds, CaptureFrameType frameType) { QMetaObject::invokeMethod(worker_, [worker = worker_, directory, bulbSeconds, frameType] { worker->captureToDirectory(directory, bulbSeconds, frameType); }, Qt::QueuedConnection); }
void SonyCamera::captureForClient(const QString &shutter, const QString &format, int bulbSeconds,
                                  CaptureFrameType frameType)
{
    QMetaObject::invokeMethod(worker_, [worker = worker_, shutter, format, bulbSeconds, frameType] {
        if (shutter.isEmpty()) { emit worker->captureOutcome(false); return; }
        worker->captureToDirectory({}, bulbSeconds, frameType, shutter, format);
    }, Qt::QueuedConnection);
}
void SonyCamera::capture(int) { emit errorOccurred(QStringLiteral("Use a capture directory or a transfer client for Sony exposures.")); }
void SonyCamera::cancelCapture() { QMetaObject::invokeMethod(worker_, &SonyWorker::cancelExposure, Qt::QueuedConnection); }
} // namespace AstroSony

#include "sonycamera.moc"
