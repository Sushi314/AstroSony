#include "fake_sony_api.h"
// Test-only stand-in for the small subset of Sony property API used by AstroSony.
#include <CameraRemote_SDK.h>
#include <atomic>
#include <cstring>

namespace {
std::atomic<CrInt64u> iso{800};
std::atomic<CrInt32u> shutterValue{(1u << 16) | 125u};
std::atomic<CrInt32u> fileTypeValue{0};
std::atomic<int> bulbTimer{-1}; // -1 absent, -2 present but unreadable.
std::atomic<int> exposureMode{-1}, shutterType{-1}, driveMode{-1}, longNr{-1}, silentMode{-1}, intervalMode{-1};
std::atomic<int> focusMode{-1}, focusIndication{-1}, afWithShutter{-1}, afPriority{-1}, s1Writes{0}, s1Value{0};
std::atomic<int> storageValue{1}, storageWritable{0}, storageChoices{0};
std::atomic<int> qualityValue{-1}, qualityWritable{0}, qualityChoices{0};
std::atomic<int> cardSlot{-1}, cardStatus{-1}, cardRemaining{-1};
std::atomic<int> cardWriting1{-1}, cardWriting2{-1}; // -1 absent, -2 unreadable
std::atomic<bool> accept{true}, writable{true}, getError{false};
std::atomic<bool> switchWritable{false};
std::atomic<int> writes{0};
}

extern "C" FAKE_SONY_API void FakePropertyReset() { iso = 800; shutterValue = (1u << 16) | 125u; fileTypeValue = 0; bulbTimer = -1; exposureMode = shutterType = driveMode = longNr = silentMode = intervalMode = -1; focusMode = focusIndication = afWithShutter = afPriority = -1; s1Writes = s1Value = 0; storageValue = 1; storageWritable = storageChoices = 0; qualityValue = -1; qualityWritable = qualityChoices = 0; cardSlot = cardStatus = cardRemaining = -1; cardWriting1 = cardWriting2 = -1; accept = true; writable = true; getError = false; switchWritable = false; writes = 0; }
extern "C" FAKE_SONY_API void FakeSwitchProperties(int focus, int format) { focusMode = focus; fileTypeValue = format; switchWritable = true; }
extern "C" FAKE_SONY_API void FakeStorage(int value, int canWrite, int choices) { storageValue = value; storageWritable = canWrite; storageChoices = choices; }
extern "C" FAKE_SONY_API void FakeLiveQuality(int value, int canWrite, int choices) { qualityValue = value; qualityWritable = canWrite; qualityChoices = choices; }
extern "C" FAKE_SONY_API int FakeLiveQualityValue() { return qualityValue; }
extern "C" FAKE_SONY_API void FakeCard(int slot, int status, int remaining) { cardSlot = slot; cardStatus = status; cardRemaining = remaining; }
extern "C" FAKE_SONY_API void FakeCardWriting(int slot1, int slot2) { cardWriting1 = slot1; cardWriting2 = slot2; }
extern "C" FAKE_SONY_API void FakeAutofocus(int mode, int enabled, int priority, int indication) { focusMode = mode; afWithShutter = enabled; afPriority = priority; focusIndication = indication; }
extern "C" FAKE_SONY_API void FakeFocusIndication(int value) { focusIndication = value; }
extern "C" FAKE_SONY_API int FakeS1Writes() { return s1Writes; }
extern "C" FAKE_SONY_API int FakeS1Value() { return s1Value; }
extern "C" FAKE_SONY_API void FakePropertyAccept(bool value) { accept = value; }
extern "C" FAKE_SONY_API void FakePropertyWritable(bool value) { writable = value; }
extern "C" FAKE_SONY_API int FakePropertyWrites() { return writes; }
extern "C" FAKE_SONY_API void FakePropertyGetError(bool value) { getError = value; }
extern "C" FAKE_SONY_API void FakePropertyShutter(CrInt32u value) { shutterValue = value; }
extern "C" FAKE_SONY_API void FakePropertyFileType(CrInt32u value) { fileTypeValue = value; }
extern "C" FAKE_SONY_API void FakePropertyBulbTimer(int value) { bulbTimer = value; }
extern "C" FAKE_SONY_API void FakePropertyBulbPrerequisites(int exposure, int shutter, int drive, int nr) { exposureMode = exposure; shutterType = shutter; driveMode = drive; longNr = nr; }
extern "C" FAKE_SONY_API void FakePropertyBulbModes(int silent, int interval) { silentMode = silent; intervalMode = interval; }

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
    *count = 5 + (timerValue != -1) + (exposureMode >= 0) + (shutterType >= 0) + (driveMode >= 0) + (longNr >= 0) + (silentMode >= 0) + (intervalMode >= 0) + (focusMode >= 0) + (focusIndication >= 0) + (afWithShutter >= 0) + 2 * (afPriority >= 0) + (focusMode >= 0) + (qualityValue >= 0) + (cardSlot >= 0) + (cardSlot >= 0 && cardStatus >= 0) + (cardSlot >= 0 && cardRemaining >= 0) + (cardWriting1 != -1) + (cardWriting2 != -1);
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
#ifdef ASTROSONY_INDI_FIXTURE
    CrInt32u speeds[] = {(1u << 16) | 125u, (1u << 16) | 8u, 0};
    shutter.SetValueSize(sizeof speeds);
    shutter.SetValues(reinterpret_cast<CrInt8u *>(speeds));
#endif
    auto &destination = (*properties)[2];
    destination.SetCode(CrDeviceProperty_StillImageStoreDestination); destination.SetValueType(CrDataType_UInt16);
    destination.SetCurrentValue(storageValue);
    destination.SetPropertyEnableFlag(storageWritable ? CrEnableValue_True : CrEnableValue_DisplayOnly);
    CrInt16u destinationOptions[3];
    int destinationCount = 0;
    for (int value = 1; value <= 3; ++value)
        if (storageChoices & (1 << (value - 1))) destinationOptions[destinationCount++] = static_cast<CrInt16u>(value);
    if (destinationCount) {
        destination.SetValueSize(destinationCount * sizeof(CrInt16u));
        destination.SetValues(reinterpret_cast<CrInt8u *>(destinationOptions));
    }
    auto &battery = (*properties)[3];
    battery.SetCode(CrDeviceProperty_BatteryRemain); battery.SetValueType(CrDataType_UInt16);
    battery.SetCurrentValue(75); battery.SetPropertyEnableFlag(CrEnableValue_DisplayOnly);
    auto &fileType = (*properties)[4];
    fileType.SetCode(CrDeviceProperty_FileType); fileType.SetValueType(CrDataType_UInt16);
    fileType.SetCurrentValue(fileTypeValue);
    if (switchWritable) {
        CrInt16u options[] = {1, 2, 3, 5};
        fileType.SetValueSize(sizeof options);
        fileType.SetValues(reinterpret_cast<CrInt8u *>(options));
    }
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
    if (focusMode >= 0) {
        auto &focus = (*properties)[next++];
        focus.SetCode(CrDeviceProperty_FocusMode); focus.SetValueType(CrDataType_UInt32);
        focus.SetCurrentValue(focusMode);
        focus.SetPropertyEnableFlag(switchWritable ? CrEnableValue_True : CrEnableValue_DisplayOnly);
        if (switchWritable) {
            CrInt32u options[] = {1, 2, 3};
            focus.SetValueSize(sizeof options);
            focus.SetValues(reinterpret_cast<CrInt8u *>(options));
        }
    }
    add(CrDeviceProperty_FocusIndication, focusIndication);
    add(CrDeviceProperty_AFWithShutter, afWithShutter);
    add(CrDeviceProperty_PrioritySetInAF_S, afPriority);
    add(CrDeviceProperty_PrioritySetInAF_C, afPriority);
    if (qualityValue >= 0) {
        auto &quality = (*properties)[next++];
        quality.SetCode(CrDeviceProperty_LiveView_Image_Quality);
        quality.SetValueType(CrDataType_UInt16);
        quality.SetCurrentValue(qualityValue);
        quality.SetPropertyEnableFlag(qualityWritable ? CrEnableValue_True : CrEnableValue_DisplayOnly);
        CrInt16u qualityOptions[2];
        int qualityCount = 0;
        for (int value = 0; value <= 1; ++value)
            if (qualityChoices & (1 << value)) qualityOptions[qualityCount++] = static_cast<CrInt16u>(value);
        if (qualityCount) {
            quality.SetValueSize(qualityCount * sizeof(CrInt16u));
            quality.SetValues(reinterpret_cast<CrInt8u *>(qualityOptions));
        }
    }
    if (cardSlot >= 0) {
        add(CrDeviceProperty_RecordingMedia, cardSlot);
        if (cardStatus >= 0) add(cardSlot == 1 ? CrDeviceProperty_MediaSLOT1_Status : CrDeviceProperty_MediaSLOT2_Status, cardStatus);
        if (cardRemaining >= 0) add(cardSlot == 1 ? CrDeviceProperty_MediaSLOT1_RemainingNumber : CrDeviceProperty_MediaSLOT2_RemainingNumber, cardRemaining);
    }
    for (int slot = 0; slot < 2; ++slot) {
        const int value = slot == 0 ? cardWriting1.load() : cardWriting2.load();
        if (value == -1) continue;
        auto &property = (*properties)[next++];
        property.SetCode(slot == 0 ? CrDeviceProperty_MediaSLOT1_WritingState : CrDeviceProperty_MediaSLOT2_WritingState);
        property.SetValueType(CrDataType_UInt8);
        property.SetCurrentValue(value >= 0 ? static_cast<CrInt64u>(value) : 0);
        property.SetPropertyEnableFlag(value == -2 ? CrEnableValue_False : CrEnableValue_DisplayOnly);
    }
    if (focusMode >= 0) {
        auto &property = (*properties)[next++];
        property.SetCode(CrDeviceProperty_S1); property.SetValueType(CrDataType_UInt16);
        property.SetCurrentValue(s1Value); property.SetPropertyEnableFlag(CrEnableValue_True);
    }
    return CrError_None;
}
CrError ReleaseDeviceProperties(CrDeviceHandle, CrDeviceProperty *properties) { delete[] properties; return CrError_None; }
CrError SetDeviceProperty(CrDeviceHandle, CrDeviceProperty *property)
{
    ++writes;
    if (property->GetCode() == CrDeviceProperty_S1) { s1Value = static_cast<int>(property->GetCurrentValue()); ++s1Writes; }
    if (property->GetCode() == CrDeviceProperty_IsoSensitivity && accept) iso = property->GetCurrentValue();
#ifdef ASTROSONY_INDI_FIXTURE
    if (property->GetCode() == CrDeviceProperty_ShutterSpeed) shutterValue = property->GetCurrentValue();
#endif
    if (property->GetCode() == CrDeviceProperty_StillImageStoreDestination && accept) storageValue = static_cast<int>(property->GetCurrentValue());
    if (property->GetCode() == CrDeviceProperty_LiveView_Image_Quality && accept) qualityValue = static_cast<int>(property->GetCurrentValue());
    if (property->GetCode() == CrDeviceProperty_FocusMode && accept && switchWritable) focusMode = static_cast<int>(property->GetCurrentValue());
    if (property->GetCode() == CrDeviceProperty_FileType && accept && switchWritable) fileTypeValue = static_cast<CrInt32u>(property->GetCurrentValue());
    return CrError_None;
}
} // namespace SCRSDK
