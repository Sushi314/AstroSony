// Test-only stand-in for the small subset of Sony property API used by AstroSony.
#include <CameraRemote_SDK.h>
#include <atomic>
#include <cstring>

namespace {
std::atomic<CrInt64u> iso{800};
std::atomic<CrInt32u> shutterValue{(1u << 16) | 125u};
std::atomic<CrInt32u> fileTypeValue{0};
std::atomic<int> magnification{-1}; // -1 absent, 0 read-only, 1 writable.
std::atomic<CrInt64u> magnificationValue{0x00000000014000f0ULL}, magnificationRequest{0};
std::atomic<int> bulbTimer{-1}; // -1 absent, -2 present but unreadable.
std::atomic<int> exposureMode{-1}, shutterType{-1}, driveMode{-1}, longNr{-1}, silentMode{-1}, intervalMode{-1};
std::atomic<bool> accept{true}, writable{true}, getError{false};
std::atomic<int> writes{0};
}

extern "C" __declspec(dllexport) void FakePropertyReset() { iso = 800; shutterValue = (1u << 16) | 125u; fileTypeValue = 0; bulbTimer = -1; exposureMode = shutterType = driveMode = longNr = silentMode = intervalMode = -1; magnification = -1; magnificationValue = 0x00000000014000f0ULL; magnificationRequest = 0; accept = true; writable = true; getError = false; writes = 0; }
extern "C" __declspec(dllexport) void FakePropertyAccept(bool value) { accept = value; }
extern "C" __declspec(dllexport) void FakePropertyWritable(bool value) { writable = value; }
extern "C" __declspec(dllexport) int FakePropertyWrites() { return writes; }
extern "C" __declspec(dllexport) void FakePropertyGetError(bool value) { getError = value; }
extern "C" __declspec(dllexport) void FakePropertyShutter(CrInt32u value) { shutterValue = value; }
extern "C" __declspec(dllexport) void FakePropertyFileType(CrInt32u value) { fileTypeValue = value; }
extern "C" __declspec(dllexport) void FakePropertyBulbTimer(int value) { bulbTimer = value; }
extern "C" __declspec(dllexport) void FakePropertyBulbPrerequisites(int exposure, int shutter, int drive, int nr) { exposureMode = exposure; shutterType = shutter; driveMode = drive; longNr = nr; }
extern "C" __declspec(dllexport) void FakePropertyBulbModes(int silent, int interval) { silentMode = silent; intervalMode = interval; }
extern "C" __declspec(dllexport) void FakePropertyMagnification(int value) { magnification = value; }
extern "C" __declspec(dllexport) CrInt64u FakePropertyMagnificationRequest() { return magnificationRequest; }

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
    *count = 5 + (timerValue != -1) + (exposureMode >= 0) + (shutterType >= 0) + (driveMode >= 0) + (longNr >= 0) + (silentMode >= 0) + (intervalMode >= 0) + (magnification >= 0);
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
    int next = 5;
    if (timerValue != -1) {
        auto &timer = (*properties)[next++];
        timer.SetCode(CrDeviceProperty_BulbTimerSetting);
        timer.SetValueType(CrDataType_UInt8);
        timer.SetCurrentValue(static_cast<CrInt64u>(timerValue));
        timer.SetPropertyEnableFlag(timerValue == -2 ? CrEnableValue_False : CrEnableValue_DisplayOnly);
    }
    const auto add = [&](CrInt32u code, int value) {
        if (value < 0) return;
        auto &property = (*properties)[next++];
        property.SetCode(code); property.SetValueType(CrDataType_UInt32);
        property.SetCurrentValue(static_cast<CrInt64u>(value));
        property.SetPropertyEnableFlag(CrEnableValue_DisplayOnly);
    };
    add(CrDeviceProperty_ExposureProgramMode, exposureMode);
    add(CrDeviceProperty_ShutterType, shutterType);
    add(CrDeviceProperty_DriveMode, driveMode);
    add(CrDeviceProperty_LongExposureNR, longNr);
    add(CrDeviceProperty_SilentMode, silentMode);
    add(CrDeviceProperty_Interval_Rec_Mode, intervalMode);
    if (magnification >= 0) {
        auto &property = (*properties)[next++];
        property.SetCode(CrDeviceProperty_Focus_Magnifier_Setting);
        property.SetValueType(CrDataType_UInt64Array);
        property.SetCurrentValue(magnificationValue);
        property.SetPropertyEnableFlag(magnification ? CrEnableValue_True : CrEnableValue_DisplayOnly);
        CrInt64u options[] = {0x00000000ffffffffULL, 0x0000000affffffffULL, 0x00000028ffffffffULL};
        property.SetValueSize(sizeof options);
        property.SetValues(reinterpret_cast<CrInt8u *>(options));
    }
    return CrError_None;
}
CrError ReleaseDeviceProperties(CrDeviceHandle, CrDeviceProperty *properties) { delete[] properties; return CrError_None; }
CrError SetDeviceProperty(CrDeviceHandle, CrDeviceProperty *property)
{
    ++writes;
    if (property->GetCode() == CrDeviceProperty_IsoSensitivity && accept) iso = property->GetCurrentValue();
    if (property->GetCode() == CrDeviceProperty_Focus_Magnifier_Setting) {
        magnificationRequest = property->GetCurrentValue();
        if (accept && property->GetValueType() == CrDataType_UInt64)
            magnificationValue = (property->GetCurrentValue() & 0xffffffff00000000ULL) | 0x014000f0ULL;
    }
    return CrError_None;
}
} // namespace SCRSDK
