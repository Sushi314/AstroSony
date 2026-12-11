// A deliberately small SDK stand-in. It is linked only into the lifecycle test
// and never communicates with a camera.
#include <CameraRemote_SDK.h>
#include <IDeviceCallback.h>

#include <atomic>
#include <mutex>
#include <thread>

namespace {
std::mutex lock;
SCRSDK::IDeviceCallback *callback = nullptr;
std::atomic<int> calls{0};
std::atomic<bool> initFails{false}, connectFails{false}, noCameras{false};
std::thread::id initThread;
bool sameReleaseThread = false;

class Info final : public SCRSDK::ICrCameraObjectInfo {
public:
    void Release() override {}
    CrChar *GetName() const override { return name_; }
    CrInt32u GetNameSize() const override { return 9; }
    CrChar *GetModel() const override { return name_; }
    CrInt32u GetModelSize() const override { return 9; }
    CrInt16 GetUsbPid() const override { return 42; }
    CrInt8u *GetId() const override { return id_; }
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
    inline static CrChar usb_[] = L"USB";
#else
    inline static CrChar name_[] = "Fake Sony";
    inline static CrChar usb_[] = "USB";
#endif
    inline static CrInt8u id_[] = {1, 2, 3};
};
class List final : public SCRSDK::ICrEnumCameraObjectInfo {
public:
    CrInt32u GetCount() const override { return 1; }
    const SCRSDK::ICrCameraObjectInfo *GetCameraObjectInfo(CrInt32u) const override { return &info_; }
    void Release() override { calls.fetch_or(16); delete this; }
private:
    Info info_;
};
}

extern "C" __declspec(dllexport) void FakeReset() {
    std::lock_guard<std::mutex> guard(lock);
    callback = nullptr; calls = 0; initFails = false; connectFails = false; noCameras = false;
    sameReleaseThread = false;
}
extern "C" __declspec(dllexport) void FakeSetInitFailure() { initFails = true; }
extern "C" __declspec(dllexport) void FakeSetConnectFailure() { connectFails = true; }
extern "C" __declspec(dllexport) void FakeSetNoCameras() { noCameras = true; }
extern "C" __declspec(dllexport) int FakeCalls() { return calls.load(); }
extern "C" __declspec(dllexport) bool FakeSameReleaseThread() { std::lock_guard<std::mutex> guard(lock); return sameReleaseThread; }
extern "C" __declspec(dllexport) void FakeConnected() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) cb->OnConnected(static_cast<SCRSDK::DeviceConnectionVersioin>(0));
}
extern "C" __declspec(dllexport) void FakeDisconnected() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) { calls.fetch_or(32); cb->OnDisconnected(0); }
}
extern "C" __declspec(dllexport) void FakeError() {
    SCRSDK::IDeviceCallback *cb;
    { std::lock_guard<std::mutex> guard(lock); cb = callback; }
    if (cb) cb->OnError(SCRSDK::CrError_Generic_Unknown);
}

namespace SCRSDK {
// The SDK header exports an unrelated inline helper that refers to this
// function. The lifecycle test never calls it.
CrError Set2byte_CharBuffer(CrInt8u **, const char *) { return CrError_Generic_Unknown; }
bool Init(CrInt32u) {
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
    calls.fetch_or(2); *list = noCameras ? nullptr : new List; return CrError_None;
}
CrError Connect(ICrCameraObjectInfo *, IDeviceCallback *cb, CrDeviceHandle *handle, CrSdkControlMode,
                CrReconnectingSet, const char *, const char *, const char *, CrInt32u, const CrInt16u *) {
    if (connectFails) { calls.fetch_or(4); return CrError_Generic_Unknown; }
    { std::lock_guard<std::mutex> guard(lock); callback = cb; }
    *handle = 1; calls.fetch_or(4); return CrError_None;
}
CrError Disconnect(CrDeviceHandle) { calls.fetch_or(8); return CrError_None; }
CrError ReleaseDevice(CrDeviceHandle) {
    // Bit 256 records an ordering violation if the callback was not delivered.
    if (!(calls.load() & 32)) calls.fetch_or(256);
    calls.fetch_or(64);
    std::lock_guard<std::mutex> guard(lock); callback = nullptr;
    return CrError_None;
}
}
