#include "sonycamera.h"

#include <CameraRemote_SDK.h>
#include <IDeviceCallback.h>

#include <QMetaObject>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QDebug>
#include <atomic>

namespace AstroSony {
namespace {
// Init/Release control process-wide SDK resources. Prevent a second backend
// from reinitializing them while a previous instance is still shutting down.
std::atomic_bool sdkInUse = false;
QString sdkError(CrInt32u code)
{
    return QStringLiteral("0x%1").arg(code, 8, 16, QLatin1Char('0'));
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
    return QStringLiteral("sony-usb:%1:%2")
        .arg(static_cast<quint16>(info->GetUsbPid()), 4, 16, QLatin1Char('0'))
        .arg(QString::fromLatin1(bytes.toHex()));
}
} // namespace

class SonyWorker final : public QObject, public SCRSDK::IDeviceCallback {
    Q_OBJECT
public:
    void discover()
    {
        if (handle_ || connecting_ || shuttingDown_) {
            emit errorOccurred(QStringLiteral("Disconnect the Sony camera before searching again."));
            emit operationBusyChanged(false);
            return;
        }
        if (!initialized_) {
            bool expected = false;
            if (!sdkInUse.compare_exchange_strong(expected, true)) {
                emit errorOccurred(QStringLiteral("Sony SDK is already in use or still shutting down."));
                emit camerasDiscovered({});
                emit operationBusyChanged(false);
                return;
            }
            initialized_ = SCRSDK::Init();
            if (!initialized_) {
                sdkInUse = false;
                emit errorOccurred(QStringLiteral("Sony SDK initialization failed. Check the SDK runtime and USB driver."));
                emit camerasDiscovered({});
                emit operationBusyChanged(false);
                return;
            }
        }
        releaseEnumeration();
        const auto error = SCRSDK::EnumCameraObjects(&enumeration_, 3);
        if (error != SCRSDK::CrError_None) {
            emit errorOccurred(QStringLiteral("Sony USB discovery failed (%1).").arg(sdkError(error)));
            releaseEnumeration();
            emit camerasDiscovered({});
            emit operationBusyChanged(false);
            return;
        }
        QList<CameraInfo> cameras;
        if (enumeration_) {
            for (CrInt32u i = 0; i < enumeration_->GetCount(); ++i) {
                const auto *info = enumeration_->GetCameraObjectInfo(i);
                if (!info || sonyString(info->GetConnectionTypeName()).compare(
                                 QStringLiteral("USB"), Qt::CaseInsensitive) != 0) continue;
                const auto id = cameraId(info);
                if (id.isEmpty()) continue;
                auto model = sonyString(info->GetModel());
                if (model.isEmpty()) model = sonyString(info->GetName());
                if (model.isEmpty()) model = QStringLiteral("Sony camera");
                cameras.append({id, model + QStringLiteral(" (Sony USB)"), false});
            }
        }
        emit camerasDiscovered(cameras);
        emit operationBusyChanged(false);
    }

    void connectCamera(const QString &id)
    {
        if (shuttingDown_ || connecting_ || handle_) {
            emit errorOccurred(QStringLiteral("A Sony camera connection is already active or pending."));
            emit operationBusyChanged(false);
            return;
        }
        const SCRSDK::ICrCameraObjectInfo *selected = nullptr;
        if (enumeration_) {
            for (CrInt32u i = 0; i < enumeration_->GetCount(); ++i) {
                const auto *info = enumeration_->GetCameraObjectInfo(i);
                if (info && sonyString(info->GetConnectionTypeName()).compare(
                                QStringLiteral("USB"), Qt::CaseInsensitive) == 0 && cameraId(info) == id) {
                    selected = info;
                    break;
                }
            }
        }
        if (!selected) {
            emit errorOccurred(QStringLiteral("The selected Sony camera is no longer in the discovery list. Search again."));
            emit operationBusyChanged(false);
            return;
        }
        connecting_ = true;
        const auto error = SCRSDK::Connect(const_cast<SCRSDK::ICrCameraObjectInfo *>(selected), this, &handle_,
                                            SCRSDK::CrSdkControlMode_Remote, SCRSDK::CrReconnecting_OFF);
        if (error != SCRSDK::CrError_None) {
            connecting_ = false;
            emit errorOccurred(QStringLiteral("Sony connection request failed (%1).").arg(sdkError(error)));
            if (handle_) requestDisconnect();
            else if (shuttingDown_) finishShutdown();
            else emit operationBusyChanged(false);
        }
    }

    void disconnectCamera()
    {
        if (connecting_) {
            disconnectRequested_ = true;
            return; // Sony forbids a new connection until OnConnected or OnError.
        }
        if (handle_) requestDisconnect();
        else if (shuttingDown_) finishShutdown();
        else emit operationBusyChanged(false);
    }

    void shutdown()
    {
        shuttingDown_ = true;
        disconnectCamera();
    }

    // Sony may call these from its own threads. Only enqueue work; the worker
    // and callback remain alive until the SDK has reported disconnection.
    void OnConnected(SCRSDK::DeviceConnectionVersioin) override
    {
        QMutexLocker lock(&callbackMutex_);
        QMetaObject::invokeMethod(this, [this] {
            connecting_ = false;
            if (shuttingDown_ || disconnectRequested_) {
                requestDisconnect();
                return;
            }
            connected_ = true;
            emit connectionChanged(true);
            emit operationBusyChanged(false);
        }, Qt::QueuedConnection);
    }
    void OnDisconnected(CrInt32u error) override
    {
        QMutexLocker lock(&callbackMutex_);
        QMetaObject::invokeMethod(this, [this, error] {
            // The callback may be dispatched concurrently with this worker.
            // Wait until its body has stopped using the callback object before
            // releasing SDK resources; never hold the lock across an SDK call.
            { QMutexLocker callbackLock(&callbackMutex_); }
            const bool unexpected = !disconnectRequested_ && !shuttingDown_;
            connecting_ = false;
            disconnectRequested_ = false;
            disconnectInProgress_ = false;
            if (connected_) { connected_ = false; emit connectionChanged(false); }
            else emit connectionChanged(false);
            if (unexpected && error) emit errorOccurred(QStringLiteral("Sony camera disconnected (%1).").arg(sdkError(error)));
            if (handle_) {
                const auto releaseError = SCRSDK::ReleaseDevice(handle_);
                if (releaseError != SCRSDK::CrError_None)
                    emit errorOccurred(QStringLiteral("Sony device cleanup failed (%1).").arg(sdkError(releaseError)));
                else handle_ = 0;
            }
            if (shuttingDown_) finishShutdown();
            else if (!handle_) emit operationBusyChanged(false);
        }, Qt::QueuedConnection);
    }
    void OnError(CrInt32u error) override
    {
        QMutexLocker lock(&callbackMutex_);
        QMetaObject::invokeMethod(this, [this, error] {
            emit errorOccurred(QStringLiteral("Sony camera error (%1).").arg(sdkError(error)));
            if (connecting_) {
                connecting_ = false;
                if (handle_) requestDisconnect();
                else if (shuttingDown_) finishShutdown();
                else emit operationBusyChanged(false);
            }
        }, Qt::QueuedConnection);
    }

signals:
    void camerasDiscovered(const QList<AstroSony::CameraInfo> &cameras);
    void connectionChanged(bool connected);
    void errorOccurred(const QString &message);
    void operationBusyChanged(bool busy);

private:
    void releaseEnumeration()
    {
        if (enumeration_) { enumeration_->Release(); enumeration_ = nullptr; }
    }
    void requestDisconnect()
    {
        if (!handle_ || disconnectInProgress_) return;
        disconnectRequested_ = true;
        disconnectInProgress_ = true;
        const auto error = SCRSDK::Disconnect(handle_);
        if (error != SCRSDK::CrError_None) {
            disconnectInProgress_ = false;
            emit errorOccurred(QStringLiteral("Sony disconnect request failed (%1); SDK resources retained until disconnection is confirmed.").arg(sdkError(error)));
            if (!shuttingDown_) emit operationBusyChanged(false);
        }
    }
    void finishShutdown()
    {
        if (connecting_ || handle_) return;
        releaseEnumeration();
        if (initialized_) {
            if (!SCRSDK::Release()) {
                emit errorOccurred(QStringLiteral("Sony SDK cleanup failed; SDK resources remain reserved."));
                return;
            }
            initialized_ = false;
            sdkInUse = false;
        }
        QThread::currentThread()->quit();
    }
    SCRSDK::ICrEnumCameraObjectInfo *enumeration_ = nullptr;
    SCRSDK::CrDeviceHandle handle_ = 0;
    bool initialized_ = false;
    bool connecting_ = false;
    bool connected_ = false;
    bool disconnectRequested_ = false;
    bool disconnectInProgress_ = false;
    bool shuttingDown_ = false;
    QMutex callbackMutex_;
};

SonyCamera::SonyCamera(QObject *parent) : CameraBackend(parent), thread_(new QThread), worker_(new SonyWorker)
{
    qRegisterMetaType<QList<AstroSony::CameraInfo>>();
    worker_->moveToThread(thread_);
    connect(worker_, &SonyWorker::camerasDiscovered, this, &CameraBackend::camerasDiscovered);
    connect(worker_, &SonyWorker::connectionChanged, this, &CameraBackend::connectionChanged);
    connect(worker_, &SonyWorker::errorOccurred, this, &CameraBackend::errorOccurred);
    connect(worker_, &SonyWorker::operationBusyChanged, this, &SonyCamera::operationBusyChanged);
    connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(thread_, &QThread::finished, this, &SonyCamera::shutdownFinished);
    thread_->start();
}

SonyCamera::~SonyCamera()
{
    // Normal GUI shutdown awaits shutdownFinished before destroying us. Keep a
    // conservative fallback for clients that fail to follow that contract.
    if (!shutdownRequested_ && thread_->isRunning())
        QMetaObject::invokeMethod(worker_, &SonyWorker::shutdown, Qt::QueuedConnection);
    if (!thread_->wait(2000)) {
        qWarning() << "Sony SDK has not confirmed disconnection; retaining worker until callback or process exit";
        connect(thread_, &QThread::finished, thread_, &QObject::deleteLater);
    } else {
        delete thread_;
    }
}

void SonyCamera::beginShutdown()
{
    if (shutdownRequested_) return;
    shutdownRequested_ = true;
    emit operationBusyChanged(true);
    QMetaObject::invokeMethod(worker_, &SonyWorker::shutdown, Qt::QueuedConnection);
}

void SonyCamera::discover() { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, &SonyWorker::discover, Qt::QueuedConnection); }
void SonyCamera::connectCamera(const QString &id) { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, [worker = worker_, id] { worker->connectCamera(id); }, Qt::QueuedConnection); }
void SonyCamera::disconnectCamera() { emit operationBusyChanged(true); QMetaObject::invokeMethod(worker_, &SonyWorker::disconnectCamera, Qt::QueuedConnection); }
void SonyCamera::setProperty(const QString &, const QString &) { emit errorOccurred(QStringLiteral("Sony camera settings are not available in this discovery milestone.")); }
void SonyCamera::capture(int) { emit errorOccurred(QStringLiteral("Sony capture is not available in this discovery milestone.")); }
void SonyCamera::cancelCapture() { emit errorOccurred(QStringLiteral("Sony capture is not available in this discovery milestone.")); }
} // namespace AstroSony

#include "sonycamera.moc"
