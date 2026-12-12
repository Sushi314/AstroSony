// Test-only stand-in for the small subset of Sony property API used by AstroSony.
#include <CameraRemote_SDK.h>
#include <atomic>
#include <cstring>

namespace {
std::atomic<CrInt64u> iso{800};
std::atomic<CrInt32u> shutterValue{(1u << 16) | 125u};
std::atomic<CrInt32u> fileTypeValue{0};
std::atomic<int> bulbTimer{-1}; // -1 means the camera did not report the setting.
std::atomic<bool> accept{true}, writable{true}, getError{false};
std::atomic<int> writes{0};
}

extern "C" __declspec(dllexport) void FakePropertyReset() { iso = 800; shutterValue = (1u << 16) | 125u; fileTypeValue = 0; bulbTimer = -1; accept = true; writable = true; getError = false; writes = 0; }
extern "C" __declspec(dllexport) void FakePropertyAccept(bool value) { accept = value; }
extern "C" __declspec(dllexport) void FakePropertyWritable(bool value) { writable = value; }
extern "C" __declspec(dllexport) int FakePropertyWrites() { return writes; }
extern "C" __declspec(dllexport) void FakePropertyGetError(bool value) { getError = value; }
extern "C" __declspec(dllexport) void FakePropertyShutter(CrInt32u value) { shutterValue = value; }
extern "C" __declspec(dllexport) void FakePropertyFileType(CrInt32u value) { fileTypeValue = value; }
extern "C" __declspec(dllexport) void FakePropertyBulbTimer(int value) { bulbTimer = value; }

namespace SCRSDK {
CrDeviceProperty::CrDeviceProperty() : code(0), valueType(CrDataType_Undefined), enableFlag(CrEnableValue_True),
    variableFlag(CrEnableValue_Variable), currentValue(0), currentStr(nullptr), valuesSize(0), values(nullptr),
    getSetValuesSize(0), getSetValues(nullptr) {}
CrDeviceProperty::~CrDeviceProperty() { delete[] values; }
bool CrDeviceProperty::IsGetEnableCurrentValue() const { return enableFlag == CrEnableValue_True || enableFlag == CrEnableValue_DisplayOnly; }
bool CrDeviceProperty::IsSetEnableCurrentValue() const { return enableFlag == CrEnableValue_True || enableFlag == CrEnableValue_SetOnly; }
void CrDeviceProperty::SetCode(CrInt32u value) { code = value; }
CrInt32u CrDeviceProperty::GetCode() const { return code; }
void CrDeviceProperty::SetValueType(CrDataType value) { valueType = value; }
CrDataType CrDeviceProperty::GetValueType() const { return valueType; }
void CrDeviceProperty::SetPropertyEnableFlag(CrPropertyEnableFlag value) { enableFlag = value; }
void CrDeviceProperty::SetCurrentValue(CrInt64u value) { currentValue = value; }
CrInt64u CrDeviceProperty::GetCurrentValue() const { return currentValue; }
void CrDeviceProperty::SetValueSize(CrInt32u value) { valuesSize = value; }
CrInt32u CrDeviceProperty::GetValueSize() const { return valuesSize; }
void CrDeviceProperty::SetValues(CrInt8u *value) { values = new CrInt8u[valuesSize]; std::memcpy(values, value, valuesSize); }
CrInt8u *CrDeviceProperty::GetValues() const { return values; }

CrError GetDeviceProperties(CrDeviceHandle, CrDeviceProperty **properties, CrInt32 *count)
{
    if (getError) { *properties = nullptr; *count = 0; return CrError_Generic_Unknown; }
    const int timerValue = bulbTimer.load();
    *count = timerValue < 0 ? 5 : 6;
    *properties = new CrDeviceProperty[*count];
    auto &sensitivity = (*properties)[0];
    sensitivity.SetCode(CrDeviceProperty_IsoSensitivity);
    sensitivity.SetValueType(CrDataType_UInt32);
    sensitivity.SetPropertyEnableFlag(writable ? CrEnableValue_True : CrEnableValue_DisplayOnly);
    sensitivity.SetCurrentValue(iso);
    CrInt32u options[] = {800, 1600};
    sensitivity.SetValueSize(sizeof options);
    sensitivity.SetValues(reinterpret_cast<CrInt8u *>(options));
    auto &shutter = (*properties)[1];
    shutter.SetCode(CrDeviceProperty_ShutterSpeed); shutter.SetValueType(CrDataType_UInt32);
    shutter.SetCurrentValue(shutterValue);
    auto &destination = (*properties)[2];
    destination.SetCode(CrDeviceProperty_StillImageStoreDestination); destination.SetValueType(CrDataType_UInt16);
    destination.SetCurrentValue(CrStillImageStoreDestination_HostPC);
    auto &battery = (*properties)[3];
    battery.SetCode(CrDeviceProperty_BatteryRemain); battery.SetValueType(CrDataType_UInt16);
    battery.SetCurrentValue(75); battery.SetPropertyEnableFlag(CrEnableValue_DisplayOnly);
    auto &fileType = (*properties)[4];
    fileType.SetCode(CrDeviceProperty_FileType); fileType.SetValueType(CrDataType_UInt16);
    fileType.SetCurrentValue(fileTypeValue);
    if (timerValue >= 0) {
        auto &timer = (*properties)[5];
        timer.SetCode(CrDeviceProperty_BulbTimerSetting);
        timer.SetValueType(CrDataType_UInt8);
        timer.SetCurrentValue(static_cast<CrInt64u>(timerValue));
        timer.SetPropertyEnableFlag(CrEnableValue_DisplayOnly);
    }
    return CrError_None;
}
CrError ReleaseDeviceProperties(CrDeviceHandle, CrDeviceProperty *properties) { delete[] properties; return CrError_None; }
CrError SetDeviceProperty(CrDeviceHandle, CrDeviceProperty *property)
{
    ++writes;
    if (property->GetCode() == CrDeviceProperty_IsoSensitivity && accept) iso = property->GetCurrentValue();
    return CrError_None;
}
} // namespace SCRSDK
