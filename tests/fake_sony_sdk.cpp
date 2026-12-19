#include "fake_sony_api.h"
// A deliberately small SDK stand-in. It is linked only into the lifecycle test
// and never communicates with a camera.
#include <CameraRemote_SDK.h>
#include <IDeviceCallback.h>

#include <atomic>
#include <algorithm>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
#ifdef ASTROSONY_INDI_FIXTURE
#include <QFile>
#include <QImage>
#include <QTimer>
extern "C" void FakePropertyReset();
extern "C" void FakeSwitchProperties(int, int);
extern "C" void FakeStorage(int, int, int);
extern "C" void FakePropertyBulbPrerequisites(int, int, int, int);
static QByteArray saveFolder;
#endif

namespace {
std::mutex lock;
SCRSDK::IDeviceCallback *callback = nullptr;
std::atomic<int> calls{0};
std::atomic<bool> initFails{false}, connectFails{false}, noCameras{false};
std::atomic<int> enumCount{0}, connectCount{0}, disconnectCount{0}, releaseCount{0};
std::atomic<bool> otherCamera{false}, reconnectEnabled{false};
std::atomic<bool> a7ivModel{false};
std::atomic<bool> duplicateCamera{false};
std::atomic<bool> lateConnectedOnRelease{false};
std::atomic<bool> terminalCallback{false};
std::thread::id initThread;
bool sameReleaseThread = false;
std::vector<CrInt8u> mediaImage;
std::atomic<int> mediaError{0};
std::atomic<int> mediaDown{0}, mediaUp{0}, mediaSave{0};
std::atomic<int> mediaSaveNumber{0};
std::atomic<bool> mediaSaveAutomaticPrefix{false};
std::atomic<int> mediaDownError{0}, mediaUpError{0}, mediaDownDelayMs{0};

class Info final : public SCRSDK::ICrCameraObjectInfo {
public:
    void Release() override {}
    CrChar *GetName() const override { return name_; }
    CrInt32u GetNameSize() const override { return 9; }
    CrChar *GetModel() const override { return a7ivModel ? a7iv_ : name_; }
    CrInt32u GetModelSize() const override { return 9; }
    CrInt16 GetUsbPid() const override { return 42; }
    CrInt8u *GetId() const override { return otherCamera ? otherId_ : id_; }
    CrInt32u GetIdSize() const override { return 3; }
    CrInt32u GetIdType() const override { return 0; }
    CrInt32u GetConnectionStatus() const override { return 0; }
    CrChar *GetConnectionTypeName() const override { return usb_; }
    CrChar *GetAdaptorName() const override { return nullptr; }
    CrChar *GetGuid() const override { return nullptr; }
    CrChar *GetPairingNecessity() const override { return nullptr; }
    CrInt16u GetAuthenticationState() const override { return 0; }
    CrInt32u GetSSHsupport() const override { return 0; }
    CrInt32u GetIPAddress() const override { return 0; }
    CrChar *GetIPAddressChar() const override { return nullptr; }
    CrInt32u GetIPAddressCharSize() const override { return 0; }
    CrInt8u *GetMACAddress() const override { return nullptr; }
    CrInt32u GetMACAddressSize() const override { return 0; }
    CrChar *GetMACAddressChar() const override { return nullptr; }
    CrInt32u GetMACAddressCharSize() const override { return 0; }
private:
#ifdef _WIN32
    inline static CrChar name_[] = L"Fake Sony";
    inline static CrChar a7iv_[] = L"ILCE-7M4";
    inline static CrChar usb_[] = L"USB";
#else
    inline static CrChar name_[] = "Fake Sony";
    inline static CrChar a7iv_[] = "ILCE-7M4";
    inline static CrChar usb_[] = "USB";
#endif
    inline static CrInt8u id_[] = {1, 2, 3};
    inline static CrInt8u otherId_[] = {4, 5, 6};
};
class List final : public SCRSDK::ICrEnumCameraObjectInfo {
public:
    CrInt32u GetCount() const override { return duplicateCamera ? 2 : 1; }
    const SCRSDK::ICrCameraObjectInfo *GetCameraObjectInfo(CrInt32u) const override { return &info_; }
    void Release() override { calls.fetch_or(16); delete this; }
private:
    Info info_;
};
}

extern "C" FAKE_SONY_API void FakeReset() {
    std::lock_guard<std::mutex> guard(lock);
    callback = nullptr; calls = 0; initFails = false; connectFails = false; noCameras = false;
    enumCount = 0; connectCount = 0; disconnectCount = 0; releaseCount = 0;
    otherCamera = false; reconnectEnabled = false; a7ivModel = false;
    duplicateCamera = false;
    lateConnectedOnRelease = false;
    terminalCallback = false;
    sameReleaseThread = false;
    mediaImage.clear(); mediaError = 0; mediaDown = 0; mediaUp = 0; mediaSave = 0;
    mediaSaveNumber = 0; mediaSaveAutomaticPrefix = false;
    mediaDownError = 0; mediaUpError = 0; mediaDownDelayMs = 0;
}
extern "C" FAKE_SONY_API void FakeA7IVModel(bool value) { a7ivModel = value; }
extern "C" FAKE_SONY_API void FakeMediaImage(const unsigned char *data, int size) {
    std::lock_guard<std::mutex> guard(lock);
    mediaImage.clear();
    if (data && size > 0) mediaImage.assign(data, data + size);
}
extern "C" FAKE_SONY_API void FakeMediaError(int error) { mediaError = error; }
extern "C" FAKE_SONY_API void FakeMediaDownBehavior(int error, int delayMs) { mediaDownError = error; mediaDownDelayMs = delayMs; }
extern "C" FAKE_SONY_API void FakeMediaUpError(int error) { mediaUpError = error; }
extern "C" FAKE_SONY_API int FakeMediaDown() { return mediaDown; }
extern "C" FAKE_SONY_API int FakeMediaUp() { return mediaUp; }
extern "C" FAKE_SONY_API int FakeMediaSave() { return mediaSave; }
extern "C" FAKE_SONY_API int FakeMediaSaveNumber() { return mediaSaveNumber; }
extern "C" FAKE_SONY_API bool FakeMediaSaveAutomaticPrefix() { return mediaSaveAutomaticPrefix; }
extern "C" FAKE_SONY_API void FakeSetInitFailure() { initFails = true; }
extern "C" FAKE_SONY_API void FakeSetConnectFailure() { connectFails = true; }
extern "C" FAKE_SONY_API void FakeSetNoCameras() { noCameras = true; }
extern "C" FAKE_SONY_API void FakeSetCameraPresent(bool present) { noCameras = !present; }
extern "C" FAKE_SONY_API void FakeSetOtherCamera(bool other) { otherCamera = other; }
extern "C" FAKE_SONY_API void FakeSetDuplicateCamera(bool duplicate) { duplicateCamera = duplicate; }
extern "C" FAKE_SONY_API void FakeSetConnectFails(bool fails) { connectFails = fails; }
extern "C" FAKE_SONY_API void FakeSetLateConnectedOnRelease(bool late) { lateConnectedOnRelease = late; }
extern "C" FAKE_SONY_API int FakeEnumCount() { return enumCount.load(); }
extern "C" FAKE_SONY_API int FakeConnectCount() { return connectCount.load(); }
extern "C" FAKE_SONY_API int FakeDisconnectCount() { return disconnectCount.load(); }
extern "C" FAKE_SONY_API int FakeReleaseCount() { return releaseCount.load(); }
extern "C" FAKE_SONY_API bool FakeReconnectEnabled() { return reconnectEnabled.load(); }
extern "C" FAKE_SONY_API int FakeCalls() { return calls.load(); }
extern "C" FAKE_SONY_API bool FakeSameReleaseThread() { std::lock_guard<std::mutex> guard(lock); return sameReleaseThread; }
extern "C" FAKE_SONY_API void FakeConnected() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) cb->OnConnected(static_cast<SCRSDK::DeviceConnectionVersioin>(0));
}
extern "C" FAKE_SONY_API void FakeDisconnected() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) { calls.fetch_or(32); terminalCallback = true; cb->OnDisconnected(0); }
}
extern "C" FAKE_SONY_API void FakeDisconnectedCode(unsigned int code) {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) { calls.fetch_or(32); terminalCallback = true; cb->OnDisconnected(code); }
}
extern "C" FAKE_SONY_API void FakeError() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) { terminalCallback = true; cb->OnError(SCRSDK::CrError_Generic_Unknown); }
}
extern "C" FAKE_SONY_API void FakeErrorCode(unsigned int code) {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) { terminalCallback = true; cb->OnError(code); }
}
extern "C" FAKE_SONY_API void FakeWarningCode(unsigned int code) {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) cb->OnWarning(code);
}

namespace SCRSDK {
CrImageInfo::CrImageInfo() : width(0), height(0), bufferSize(0) {}
CrImageInfo::~CrImageInfo() = default;
CrInt32u CrImageInfo::GetBufferSize() const {
    std::lock_guard<std::mutex> guard(lock);
    return static_cast<CrInt32u>(mediaImage.size());
}
CrImageDataBlock::CrImageDataBlock() : frameNo(0), size(0), pData(nullptr), imageSize(0), timeCode(0) {}
CrImageDataBlock::~CrImageDataBlock() = default;
void CrImageDataBlock::SetSize(CrInt32u value) { size = value; }
CrInt32u CrImageDataBlock::GetSize() const { return size; }
void CrImageDataBlock::SetData(CrInt8u *value) { pData = value; }
CrInt8u *CrImageDataBlock::GetImageData() const { return pData; }
CrInt32u CrImageDataBlock::GetImageSize() const {
    std::lock_guard<std::mutex> guard(lock);
    return static_cast<CrInt32u>(mediaImage.size());
}
CrInt32u CrImageDataBlock::GetFrameNo() const { return 1; }
CrError GetLiveViewImageInfo(CrDeviceHandle, CrImageInfo *) { return mediaError; }
CrError GetLiveViewImage(CrDeviceHandle, CrImageDataBlock *image) {
    std::lock_guard<std::mutex> guard(lock);
    if (mediaError) return mediaError;
    if (!image || image->GetSize() < mediaImage.size()) return CrError_Generic_InvalidParameter;
    std::memcpy(image->GetImageData(), mediaImage.data(), mediaImage.size());
    return CrError_None;
}
CrError SetSaveInfo(CrDeviceHandle, CrChar *folder, CrChar *prefix, CrInt32 number) {
#ifdef ASTROSONY_INDI_FIXTURE
    saveFolder = folder;
#endif
    mediaSaveNumber = number;
    mediaSaveAutomaticPrefix = prefix && *prefix == 0;
    ++mediaSave; return mediaError;
}
CrError SendCommand(CrDeviceHandle, CrInt32u command, CrCommandParam param) {
    if (command != CrCommandId_Release) return CrError_Generic_InvalidParameter;
    if (param == CrCommandParam_Down) {
        ++mediaDown;
        std::this_thread::sleep_for(std::chrono::milliseconds(mediaDownDelayMs.load()));
        if (mediaDownError) return mediaDownError;
    }
    if (param == CrCommandParam_Up) { ++mediaUp; if (mediaUpError) return mediaUpError; }
#ifdef ASTROSONY_INDI_FIXTURE
    if (param == CrCommandParam_Up) {
        const auto arw = qgetenv("ASTROSONY_TEST_ARW");
        // Sony can restart its computer-only transfer counter on each connection.
        auto path = saveFolder + (arw.isEmpty() ? "/DSC00001.JPG" : "/DSC00001.ARW");
        if (arw.isEmpty()) {
            QImage frame(7008, 4672, QImage::Format_RGB888);
            frame.fill(Qt::white);
            if (!frame.save(QString::fromUtf8(path))) return CrError_Generic_Unknown;
        } else if (!QFile::copy(QString::fromUtf8(arw), QString::fromUtf8(path))) return CrError_Generic_Unknown;
        callback->OnCompleteDownload(path.data());
    }
#endif
    return mediaError;
}
// The SDK header exports an unrelated inline helper that refers to this
// function. The lifecycle test never calls it.
CrError Set2byte_CharBuffer(CrInt8u **, const char *) { return CrError_Generic_Unknown; }
bool Init(CrInt32u) {
#ifdef ASTROSONY_INDI_FIXTURE
    FakePropertyReset();
    FakeA7IVModel(true);
    FakeSwitchProperties(1, 2);
    FakeStorage(2, 1, 7);
    FakePropertyBulbPrerequisites(1, 2, 1, 1);
#endif
    calls.fetch_or(1);
    std::lock_guard<std::mutex> guard(lock); initThread = std::this_thread::get_id();
    return !initFails;
}
bool Release() {
    calls.fetch_or(128);
    std::lock_guard<std::mutex> guard(lock); sameReleaseThread = initThread == std::this_thread::get_id();
    return true;
}
CrError EnumCameraObjects(ICrEnumCameraObjectInfo **list, CrInt8u) {
    ++enumCount; calls.fetch_or(2); *list = noCameras ? nullptr : new List; return CrError_None;
}
CrError Connect(ICrCameraObjectInfo *, IDeviceCallback *cb, CrDeviceHandle *handle, CrSdkControlMode,
                CrReconnectingSet reconnect, const char *, const char *, const char *, CrInt32u, const CrInt16u *) {
    reconnectEnabled = reconnect != CrReconnecting_OFF;
    if (connectFails) { ++connectCount; calls.fetch_or(4); return CrError_Generic_Unknown; }
    terminalCallback = false;
    { std::lock_guard<std::mutex> guard(lock); callback = cb; }
    *handle = 1; calls.fetch_or(4); ++connectCount;
#ifdef ASTROSONY_INDI_FIXTURE
    // Connect returns before the terminal callback. Exercise the worker
    // event loop and the INDI dispatch bridge independently of that return.
    QTimer::singleShot(100, [] { FakeConnected(); });
#endif
    return CrError_None;
}
CrError Disconnect(CrDeviceHandle) {
    ++disconnectCount; calls.fetch_or(8);
#ifdef ASTROSONY_INDI_FIXTURE
    FakeDisconnected();
#endif
    return CrError_None;
}
CrError ReleaseDevice(CrDeviceHandle) {
    ++releaseCount;
    // Bit 256 records cleanup before an SDK terminal callback. Connection
    // failure can terminate in OnError without an OnDisconnected callback.
    if (!terminalCallback) calls.fetch_or(256);
    calls.fetch_or(64);
    SCRSDK::IDeviceCallback *oldCallback;
    { std::lock_guard<std::mutex> guard(lock); oldCallback = callback; callback = nullptr; }
    // Queue an old-generation callback before ReleaseDevice returns. It must
    // not reconnect the just-released device or affect a newer attempt.
    if (oldCallback && lateConnectedOnRelease.exchange(false))
        oldCallback->OnConnected(static_cast<DeviceConnectionVersioin>(0));
    return CrError_None;
}
}
