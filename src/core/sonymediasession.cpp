#include "sonymediasession.h"

#include <QDir>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QScopeGuard>
#include <QUuid>
#include <filesystem>
#include <limits>
#include <system_error>

namespace AstroSony {
namespace {
QString normalizedExtension(QString extension)
{
    extension = extension.toLower();
    if (extension.startsWith(QLatin1Char('.'))) extension.remove(0, 1);
    if (extension == QStringLiteral("jpeg")) return QStringLiteral("jpg");
    return extension;
}
} // namespace

SonyMediaSession::SonyMediaSession(QObject *parent, std::function<QDate()> dateProvider)
    : QObject(parent), dateProvider_(std::move(dateProvider))
{
    liveTimer_.setParent(this);
    shutterTimer_.setParent(this);
    captureTimer_.setParent(this);
    autofocusTimer_.setParent(this);
    autofocusTimer_.setInterval(150);
    connect(&autofocusTimer_, &QTimer::timeout, this, &SonyMediaSession::pollAutofocus);
    cardWritingTimer_.setParent(this);
    cardWritingTimer_.setInterval(200);
    connect(&cardWritingTimer_, &QTimer::timeout, this, &SonyMediaSession::pollCardWriting);
    bulbTimer_.setParent(this);
    liveTimer_.setInterval(100);
    connect(&liveTimer_, &QTimer::timeout, this, &SonyMediaSession::pollFrame);
    shutterTimer_.setSingleShot(true);
    shutterTimer_.setObjectName(QStringLiteral("sonyShutterRelease"));
    connect(&shutterTimer_, &QTimer::timeout, this, [this] {
        if (!releasePressedShutter()) handleReleaseFailure();
        else finishIfTransfersComplete();
    });
    captureTimer_.setSingleShot(true);
    captureTimer_.setObjectName(QStringLiteral("sonyCaptureTimeout"));
    connect(&captureTimer_, &QTimer::timeout, this, [this] {
        // A missing callback does not prove the camera is idle: request a
        // connection reset and retain every staged file for recovery.
        if (!capturePending_) return;
        cardWritingTimer_.stop();
        if (bulbCapture_) emit diagnosticMessage(tr("BULB transfer did not complete within the allowed time; capture outcome is unknown."));
        capturePending_ = false;
        captureUncertain_ = true;
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Capture completion timed out; result unknown. Resetting camera connection."));
        reportStagedFiles();
        emit captureNeedsReset();
    });
}

void SonyMediaSession::startLiveView(SCRSDK::CrDeviceHandle handle)
{
    handle_ = handle;
    frameOutstanding_ = false;
    liveErrorReported_ = false;
    if (handle_) liveTimer_.start();
}

void SonyMediaSession::stopLiveView()
{
    liveTimer_.stop();
    frameOutstanding_ = false;
    handle_ = 0;
}

void SonyMediaSession::acknowledgeFrame()
{
    frameOutstanding_ = false;
}

void SonyMediaSession::pollFrame()
{
    if (!handle_ || frameOutstanding_) return;
    const auto frame = SonyMedia::readLiveFrame(handle_);
    if (!frame.result.ok()) {
        if (!liveErrorReported_) reportError(frame.result);
        liveErrorReported_ = true;
        return;
    }
    const QImage image = QImage::fromData(frame.jpeg, "JPEG");
    if (image.isNull()) {
        if (!liveErrorReported_) emit errorOccurred(tr("The live-view image could not be decoded."));
        liveErrorReported_ = true;
        return;
    }
    liveErrorReported_ = false;
    frameOutstanding_ = true;
    emit frameReady(image);
}

void SonyMediaSession::capture(SCRSDK::CrDeviceHandle handle, const QString &directory,
                               const QStringList &expectedExtensions, qint64 exposureDurationMs, bool bulb,
                               bool cameraOnly, bool cardRequired, CaptureFrameType frameType, bool handOff)
{
    if (bulb) emit diagnosticMessage(tr("BULB requested duration: %1 ms.").arg(exposureDurationMs));
    if (pressedHandle_ || capturePending_ || (autofocusHandle_ && !autofocusBypass_)) {
        const QString message = tr("A capture is already in progress; the new request was rejected.");
        emit errorOccurred(message);
        emit captureRejected(message);
        return;
    }
    if (!handle || captureUncertain_) {
        emit errorOccurred(tr("The camera is unavailable or its capture state is unknown."));
        emit captureOutcome(false);
        return;
    }
    const QFileInfo base(directory);
    if (bulb && exposureDurationMs <= 0) {
        emit errorOccurred(tr("A positive BULB exposure duration is required."));
        emit captureOutcome(false);
        return;
    }
    if (!cameraOnly && !handOff && (directory.isEmpty() || !base.exists() || !base.isDir() || !base.isWritable())) {
        emit errorOccurred(tr("The save directory does not exist or is not writable."));
        emit captureOutcome(false);
        return;
    }
    handOff_ = handOff;
    if (!autofocusBypass_ && beginAutofocus(handle, directory, expectedExtensions,
                                            exposureDurationMs, bulb, cameraOnly, cardRequired, frameType)) return;
    autofocusBypass_ = false;
    pendingFrameType_ = frameType;
    const auto autofocusCleanup = qScopeGuard([this] {
        if (autofocusHandle_ && !capturePending_ && !releaseAutofocus()) {
            captureUncertain_ = true;
            emit captureNeedsReset();
        }
    });
    QString captureDirectory;
    const QString stagingRoot = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                                    .filePath(QStringLiteral("capture-staging"));
    if (!QDir().mkpath(stagingRoot)) {
        emit errorOccurred(tr("Could not create the private transfer staging directory: %1").arg(stagingRoot));
        emit captureOutcome(false);
        return;
    }
    captureDirectory = QDir(stagingRoot).filePath(
        QStringLiteral("AstroSony-") + QUuid::createUuid().toString(QUuid::Id128));
    std::error_code filesystemError;
#ifdef _WIN32
    const std::filesystem::path nativePath(captureDirectory.toStdWString());
#else
    const std::filesystem::path nativePath(QFile::encodeName(captureDirectory).constData());
#endif
    if (!std::filesystem::create_directory(nativePath, filesystemError)) {
        emit errorOccurred(tr("Could not create a unique capture directory: %1").arg(captureDirectory));
        emit captureOutcome(false);
        return;
    }
    // Keep even an empty capture directory on failure: a transfer may still be
    // in flight or the SDK may deliver a delayed callback.
    if (handOff_) emit diagnosticMessage(tr("INDI SetSaveInfo automatic naming, private transfer directory: %1").arg(captureDirectory));
    const auto save = SonyMedia::setSaveDirectory(handle, captureDirectory);
    if (!save.ok()) { reportError(save); emit captureOutcome(false); return; }
    if (handOff_) emit diagnosticMessage(tr("Sony SetSaveInfo succeeded. Ekos controls permanent FITS naming."));
    transferDirectories_.append(captureDirectory);
    const QDate exposureDate = dateProvider_();
    if (!exposureDate.isValid()) {
        emit errorOccurred(tr("Could not determine the local capture date."));
        emit captureOutcome(false);
        return;
    }
    if (bulb) {
        resumeLiveAfterBulb_ = liveTimer_.isActive();
        liveTimer_.stop();
    }
    bulbCapture_ = bulb;
    QElapsedTimer exposureClock;
    exposureClock.start(); // Includes latency of the synchronous SDK Down call.
    captureCommandClock_.start();
    // Events have no exposure ID. Reject an event too early to describe this
    // exposure, allowing 50 ms for camera/command clock differences.
    earliestCaptureEventMs_ = bulb ? 0 : qMax(qint64(0), exposureDurationMs - 50);
    if (bulb) {
        bulbExposureClock_.start();
        emit diagnosticMessage(tr("BULB exposure start: issuing shutter Down."));
    }
    emit shutterRequested(QDateTime::currentMSecsSinceEpoch());
    const auto press = SonyMedia::pressShutter(handle);
    const qint64 downLatencyMs = exposureClock.elapsed();
    if (!bulb) emit diagnosticMessage(tr("Sony shutter Down returned 0x%1 after %2 ms; capture completion remains pending.")
                                      .arg(static_cast<quint32>(press.sdkError), 8, 16, QLatin1Char('0')).arg(downLatencyMs));
    if (bulb) {
        emit diagnosticMessage(tr("BULB shutter Down returned 0x%1 after %2 ms.")
                               .arg(static_cast<quint32>(press.sdkError), 8, 16, QLatin1Char('0'))
                               .arg(downLatencyMs));
    }
    if (bulb && downLatencyMs >= 100) {
        emit diagnosticMessage(tr("SDK shutter Down took %1 ms; release cannot be sent while the SDK call is blocked.")
                               .arg(downLatencyMs));
    }
    if (!press.ok()) {
        reportError(press);
        emit diagnosticMessage(tr("SDK shutter Down returned 0x%1; requesting a best-effort Up because the camera state is unknown.")
                               .arg(static_cast<quint32>(press.sdkError), 8, 16, QLatin1Char('0')));
        const auto release = SonyMedia::releaseShutter(handle);
        emit diagnosticMessage(tr("Best-effort SDK shutter Up returned 0x%1; camera-side termination is unconfirmed.")
                               .arg(static_cast<quint32>(release.sdkError), 8, 16, QLatin1Char('0')));
        if (bulb) emit diagnosticMessage(tr("BULB best-effort release returned %1 ms after the shutter Down request.")
                                         .arg(bulbExposureClock_.elapsed()));
        if (!release.ok()) reportError(release);
        captureUncertain_ = true;
        emit captureOutcome(false);
        emit captureNeedsReset();
        return;
    }
    pendingDirectory_ = captureDirectory;
    pendingDestination_ = base.absoluteFilePath();
    cameraOnly_ = cameraOnly;
    cardRequired_ = cardRequired;
    cardCaptured_ = false;
    cardReady_ = false;
    cardWaitReported_ = false;
    captureHandle_ = handle;
    pendingDate_ = exposureDate;
    receivedFiles_.clear();
    expectedExtensions_.clear();
    receivedExtensions_.clear();
    for (const QString &extension : expectedExtensions) {
        const QString normalized = normalizedExtension(extension);
        if (!normalized.isEmpty()) expectedExtensions_.insert(normalized);
    }
    capturePending_ = true;
    constexpr qint64 transferAllowanceMs = 120000;
    // Long-exposure noise reduction may occupy the camera for another full
    // exposure duration before the transfer can start. This allowance avoids
    // calling an otherwise normal long BULB capture a transfer failure.
    const qint64 multiplier = bulb ? 2 : 1;
    const qint64 maxExposureMs = (std::numeric_limits<int>::max() - transferAllowanceMs) / multiplier;
    const auto timeoutMs = qBound(qint64(0), exposureDurationMs, maxExposureMs) * multiplier
                           + transferAllowanceMs;
    captureTimer_.start(static_cast<int>(timeoutMs));
    emit captureStateChanged(true, bulb ? tr("BULB exposure in progress.") :
                             tr("Waiting for capture transfer."));
    pressedHandle_ = handle;
    if (bulb) {
        const qint64 offsetMs = exposureClock.elapsed();
        const qint64 remainingMs = qMax(qint64(0), exposureDurationMs - offsetMs);
        if (remainingMs == 0) {
            emit exposureProgress(exposureDurationMs, 0);
            finishBulb(false);
        } else {
            bulbTimer_.start(remainingMs,
                [this, offsetMs, exposureDurationMs](qint64 elapsed, qint64) {
                    const auto total = qMin(exposureDurationMs, offsetMs + elapsed);
                    emit exposureProgress(total, qMax(qint64(0), exposureDurationMs - total));
                },
                [this](bool cancelled) { finishBulb(cancelled); });
        }
    } else {
        shutterTimer_.start(35);
    }
}

bool SonyMediaSession::beginAutofocus(SCRSDK::CrDeviceHandle handle, const QString &directory,
                                      const QStringList &extensions, qint64 duration, bool bulb,
                                      bool cameraOnly, bool cardRequired, CaptureFrameType frameType)
{
    SCRSDK::CrDeviceProperty *properties = nullptr;
    CrInt32 count = 0;
    const auto result = SCRSDK::GetDeviceProperties(handle, &properties, &count);
    if (result != SCRSDK::CrError_None || !properties || count <= 0) {
        if (properties) SCRSDK::ReleaseDeviceProperties(handle, properties);
        emit errorOccurred(tr("Camera focus settings could not be read. Reconnect the camera and retry capture."));
        emit captureOutcome(false);
        return true;
    }
    CrInt64u focus = 0, afWithShutter = 0, priorityS = 0, priorityC = 0;
    bool focusPresent = false, focusReadable = false;
    SCRSDK::CrDeviceProperty *s1 = nullptr;
    if (result == SCRSDK::CrError_None && properties) {
        for (CrInt32 i = 0; i < count; ++i) {
            auto &p = properties[i];
            if (p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_WritingState) cardWritingKnown_[0] = true;
            if (p.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT2_WritingState) cardWritingKnown_[1] = true;
            if (p.GetCode() == SCRSDK::CrDeviceProperty_S1 && p.IsSetEnableCurrentValue()) s1 = &p;
            if (p.GetCode() == SCRSDK::CrDeviceProperty_FocusMode) {
                focusPresent = true;
                focusReadable = p.IsGetEnableCurrentValue();
            }
            if (!p.IsGetEnableCurrentValue()) continue;
            if (p.GetCode() == SCRSDK::CrDeviceProperty_FocusMode) focus = p.GetCurrentValue();
            else if (p.GetCode() == SCRSDK::CrDeviceProperty_AFWithShutter) afWithShutter = p.GetCurrentValue();
            else if (p.GetCode() == SCRSDK::CrDeviceProperty_PrioritySetInAF_S) priorityS = p.GetCurrentValue();
            else if (p.GetCode() == SCRSDK::CrDeviceProperty_PrioritySetInAF_C) priorityC = p.GetCurrentValue();
        }
    }
    if (focusPresent && !focusReadable) {
        SCRSDK::ReleaseDeviceProperties(handle, properties);
        emit errorOccurred(tr("The camera's focus mode is temporarily unavailable. Check the lens and camera settings, then retry."));
        emit captureOutcome(false);
        return true;
    }
    if (!focusPresent) emit diagnosticMessage(tr("The camera did not report a focus-mode property; using the standard shutter command. Confirm focus on the camera or lens."));
    const bool af = focus == SCRSDK::CrFocus_AF_S || focus == SCRSDK::CrFocus_AF_C ||
                    focus == SCRSDK::CrFocus_AF_A || focus == SCRSDK::CrFocus_AF_D ||
                    focus == SCRSDK::CrFocus_DMF;
    if (focusPresent && !af && focus != SCRSDK::CrFocus_MF && focus != SCRSDK::CrFocus_PF) {
        SCRSDK::ReleaseDeviceProperties(handle, properties);
        emit errorOccurred(tr("The camera reported an unrecognized focus mode. Check the camera and lens settings, then retry."));
        emit captureOutcome(false);
        return true;
    }
    if (!af || afWithShutter == SCRSDK::CrAFWithShutter_Off) {
        if (properties) SCRSDK::ReleaseDeviceProperties(handle, properties);
        return false;
    }
    // A missing property is not a reliable indication of the physical AF
    // switch or the AF-with-shutter configuration. Do not silently change it.
    if (!s1 || afWithShutter != SCRSDK::CrAFWithShutter_On) {
        if (properties) SCRSDK::ReleaseDeviceProperties(handle, properties);
        emit errorOccurred(tr("Autofocus capture is unavailable: the camera did not report a writable half-press or AF w/ Shutter state. Check those camera settings."));
        emit captureOutcome(false);
        return true;
    }
    autofocusPropertyType_ = s1->GetValueType();
    s1->SetCurrentValue(SCRSDK::CrLockIndicator_Locked);
    const auto set = SCRSDK::SetDeviceProperty(handle, s1);
    SCRSDK::ReleaseDeviceProperties(handle, properties);
    emit diagnosticMessage(tr("Sony autofocus half-press returned 0x%1 (focus mode %2, AF w/ Shutter %3).")
                           .arg(static_cast<quint32>(set), 8, 16, QLatin1Char('0')).arg(focus).arg(afWithShutter));
    autofocusHandle_ = handle;
    if (set != SCRSDK::CrError_None) {
        const bool released = releaseAutofocus();
        emit errorOccurred(tr("Could not initiate autofocus. Check the lens and camera AF settings."));
        emit captureOutcome(false);
        if (!released) { captureUncertain_ = true; emit captureNeedsReset(); }
        return true;
    }
    autofocusReleasePriority_ = (focus == SCRSDK::CrFocus_AF_C ? priorityC : priorityS) == SCRSDK::CrPrioritySetInAF_Release;
    autofocusDirectory_ = directory;
    autofocusExtensions_ = extensions;
    autofocusDuration_ = duration;
    autofocusBulb_ = bulb;
    autofocusCameraOnly_ = cameraOnly;
    autofocusCardRequired_ = cardRequired;
    autofocusFrameType_ = frameType;
    autofocusClock_.start();
    emit captureStateChanged(true, tr("Waiting for autofocus."));
    autofocusTimer_.start();
    return true;
}

void SonyMediaSession::pollAutofocus()
{
    if (!autofocusHandle_) { autofocusTimer_.stop(); return; }
    SCRSDK::CrDeviceProperty *properties = nullptr;
    CrInt32 count = 0;
    CrInt64u indication = 0;
    const auto result = SCRSDK::GetDeviceProperties(autofocusHandle_, &properties, &count);
    if (result == SCRSDK::CrError_None && properties) {
        for (CrInt32 i = 0; i < count; ++i)
            if (properties[i].GetCode() == SCRSDK::CrDeviceProperty_FocusIndication && properties[i].IsGetEnableCurrentValue())
                indication = properties[i].GetCurrentValue();
    }
    if (properties) SCRSDK::ReleaseDeviceProperties(autofocusHandle_, properties);
    const bool focused = indication == SCRSDK::CrFocusIndicator_Focused_AF_S ||
                         indication == SCRSDK::CrFocusIndicator_Focused_AF_C;
    if (focused || (autofocusReleasePriority_ && autofocusClock_.elapsed() >= 350)) {
        autofocusTimer_.stop();
        emit diagnosticMessage(tr("Autofocus indication 0x%1 after %2 ms; sending shutter release (camera priority retained).")
                               .arg(indication, 0, 16).arg(autofocusClock_.elapsed()));
        autofocusBypass_ = true;
        capture(autofocusHandle_, autofocusDirectory_, autofocusExtensions_, autofocusDuration_,
                autofocusBulb_, autofocusCameraOnly_, autofocusCardRequired_, autofocusFrameType_, handOff_);
    } else if (autofocusClock_.elapsed() >= 5000) {
        const bool released = releaseAutofocus();
        emit errorOccurred(tr("Autofocus did not confirm focus. Aim at a higher-contrast subject, check the lens AF switch and AF w/ Shutter, or use manual focus."));
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Autofocus did not confirm focus; no shutter command was sent."));
        if (!released) { captureUncertain_ = true; emit captureNeedsReset(); }
    }
}

bool SonyMediaSession::releaseAutofocus()
{
    autofocusTimer_.stop();
    if (!autofocusHandle_) return true;
    const auto handle = autofocusHandle_;
    autofocusHandle_ = 0;
    SCRSDK::CrDeviceProperty property;
    property.SetCode(SCRSDK::CrDeviceProperty_S1);
    property.SetValueType(autofocusPropertyType_);
    property.SetCurrentValue(SCRSDK::CrLockIndicator_Unlocked);
    const auto result = SCRSDK::SetDeviceProperty(handle, &property);
    emit diagnosticMessage(tr("Sony autofocus half-press release returned 0x%1.")
                           .arg(static_cast<quint32>(result), 8, 16, QLatin1Char('0')));
    if (result != SCRSDK::CrError_None) emit errorOccurred(tr("Could not release the autofocus half-press; camera state is unknown."));
    return result == SCRSDK::CrError_None;
}

void SonyMediaSession::cameraCaptureCompleted()
{
    if (!capturePending_ || !cardRequired_) return;
    if ((bulbCapture_ && pressedHandle_) || !captureCommandClock_.isValid()
        || captureCommandClock_.elapsed() < earliestCaptureEventMs_) {
        emit diagnosticMessage(tr("Ignored a premature Sony captured event while this exposure was still in progress."));
        return;
    }
    cardCaptured_ = true;
    emit diagnosticMessage(tr("Sony CrNotify_Captured_Event: SDK reports an image saved to camera memory; separate card-file verification is unavailable."));
    pollCardWriting();
}

void SonyMediaSession::pollCardWriting()
{
    if (!capturePending_ || !cardRequired_ || !cardCaptured_ || !captureHandle_) {
        cardWritingTimer_.stop();
        return;
    }
    SCRSDK::CrDeviceProperty *properties = nullptr;
    CrInt32 count = 0;
    const auto result = SCRSDK::GetDeviceProperties(captureHandle_, &properties, &count);
    const bool validRead = result == SCRSDK::CrError_None && properties && count >= 0;
    bool readable[2] = {}, present[2] = {};
    CrInt64u writing[2] = {};
    bool cardStatusReadable[2] = {};
    CrInt64u cardStatus[2] = {};
    CrInt64u recordingMedia = 0;
    bool mediaKnown = false;
    if (validRead) {
        for (CrInt32 i = 0; i < count; ++i) {
            const auto &property = properties[i];
            if (property.GetCode() == SCRSDK::CrDeviceProperty_RecordingMedia
                && property.IsGetEnableCurrentValue()) {
                recordingMedia = property.GetCurrentValue();
                mediaKnown = true;
            }
            const int statusSlot = property.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_Status ? 0 :
                                   property.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT2_Status ? 1 : -1;
            if (statusSlot >= 0 && property.IsGetEnableCurrentValue()) {
                cardStatusReadable[statusSlot] = true;
                cardStatus[statusSlot] = property.GetCurrentValue();
            }
            const int slot = property.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT1_WritingState ? 0 :
                             property.GetCode() == SCRSDK::CrDeviceProperty_MediaSLOT2_WritingState ? 1 : -1;
            if (slot < 0) continue;
            present[slot] = true;
            cardWritingKnown_[slot] = true;
            readable[slot] = property.IsGetEnableCurrentValue();
            if (readable[slot]) writing[slot] = property.GetCurrentValue();
        }
    }
    if (properties) SCRSDK::ReleaseDeviceProperties(captureHandle_, properties);

    // A missing property is distinct from a temporarily unreadable one. Some
    // models do not expose writing state, so the documented captured event is
    // their only camera-side completion signal. If the selected slot is not
    // known (including simultaneous/sort recording), inspect every reported
    // slot rather than guessing which card the camera used.
    const int activeSlot = mediaKnown && recordingMedia == SCRSDK::CrRecordingMedia_Slot1 ? 0 :
                           mediaKnown && recordingMedia == SCRSDK::CrRecordingMedia_Slot2 ? 1 : -1;
    int badSlot = -1;
    if (activeSlot >= 0 && cardStatusReadable[activeSlot]
        && cardStatus[activeSlot] != SCRSDK::CrSlotStatus_OK) {
        badSlot = activeSlot;
    } else if (mediaKnown && recordingMedia == SCRSDK::CrRecordingMedia_SimultaneousRecording) {
        for (int slot = 0; slot < 2; ++slot) {
            if (cardStatusReadable[slot] && cardStatus[slot] != SCRSDK::CrSlotStatus_OK) badSlot = slot;
        }
    } else if (mediaKnown && recordingMedia == SCRSDK::CrRecordingMedia_SortRecording
               && cardStatusReadable[0] && cardStatusReadable[1]
               && cardStatus[0] != SCRSDK::CrSlotStatus_OK && cardStatus[1] != SCRSDK::CrSlotStatus_OK) {
        badSlot = 0;
    }
    if (badSlot >= 0) {
        emit errorOccurred(tr("Camera card slot %1 reports a card error, missing or locked card. The capture result is unknown; check the card and camera display.")
                           .arg(badSlot + 1));
        // Also releases an outstanding shutter, retains any partial host
        // transfer and resets the unknown camera state. Do not infer failure
        // from remaining shots reaching zero: this may be the final good shot.
        cancelCapture();
        return;
    }
    bool wait = !validRead;
    bool checked = false;
    for (int slot = 0; slot < 2; ++slot) {
        if (activeSlot >= 0 && activeSlot != slot) continue;
        if (!present[slot]) {
            // If this session has already reported the property, its absence
            // is temporary/unknown, not evidence of an unsupported feature.
            if (cardWritingKnown_[slot]) wait = true;
            continue;
        }
        checked = true;
        if (!readable[slot] || writing[slot] != SCRSDK::CrMediaSlotWritingState_NotWriting) wait = true;
    }
    if (wait) {
        if (!cardWaitReported_) {
            emit diagnosticMessage(tr("Waiting for the camera's card writing state to become idle."));
            cardWaitReported_ = true;
        }
        if (!cardWritingTimer_.isActive()) cardWritingTimer_.start();
        return;
    }
    cardWritingTimer_.stop();
    cardReady_ = true;
    emit diagnosticMessage(checked
        ? tr("Camera reports the selected card writing state is idle; card-file readback is unavailable.")
        : tr("Card writing state is not exposed; using the camera capture event without independent card-file verification."));
    finishIfTransfersComplete();
}

void SonyMediaSession::cameraStorageError()
{
    if (!capturePending_ && !autofocusHandle_) return;
    emit errorOccurred(tr("The Sony SDK reports that computer storage is full. Free space in the capture destination, then retry."));
    cancelCapture();
}

void SonyMediaSession::finishBulb(bool cancelled)
{
    if (cancelled) {
        emit diagnosticMessage(stoppingForDisconnect_
            ? tr("BULB cancelled due to disconnection or shutdown; requesting shutter Up.")
            : tr("BULB cancellation requested; requesting shutter Up."));
    }
    const bool released = releasePressedShutter();
    if (cancelled || !released) {
        captureUncertain_ = true;
        if (capturePending_) {
            captureTimer_.stop();
            capturePending_ = false;
            emit captureOutcome(false);
            emit captureStateChanged(false, tr("Exposure interrupted; camera state and result are unknown."));
            reportStagedFiles();
        }
        if (!stoppingForDisconnect_) emit captureNeedsReset();
    } else {
        emit captureStateChanged(true, cameraOnly_ ? tr("BULB release requested; waiting for the camera capture event.")
                                                  : tr("BULB release requested; waiting for image transfer."));
        if (resumeLiveAfterBulb_ && handle_) liveTimer_.start();
        finishIfTransfersComplete();
    }
    resumeLiveAfterBulb_ = false;
}

bool SonyMediaSession::releasePressedShutter()
{
    shutterTimer_.stop();
    if (!pressedHandle_) return releaseAutofocus();
    const auto handle = pressedHandle_;
    pressedHandle_ = 0;
    const qint64 elapsedBeforeRelease = bulbCapture_ && bulbExposureClock_.isValid()
                                            ? bulbExposureClock_.elapsed() : -1;
    const auto release = SonyMedia::releaseShutter(handle);
    if (!bulbCapture_) emit diagnosticMessage(tr("Sony shutter Up returned 0x%1; awaiting capture completion.")
                                              .arg(static_cast<quint32>(release.sdkError), 8, 16, QLatin1Char('0')));
    if (elapsedBeforeRelease >= 0) {
        emit diagnosticMessage(tr("BULB shutter Up returned 0x%1; command interval %2 ms, release returned at %3 ms. Camera-side shutter timing is unconfirmed.")
                               .arg(static_cast<quint32>(release.sdkError), 8, 16, QLatin1Char('0'))
                               .arg(elapsedBeforeRelease).arg(bulbExposureClock_.elapsed()));
    }
    if (!release.ok()) {
        reportError(release);
        releaseAutofocus();
        return false;
    }
    return releaseAutofocus();
}

void SonyMediaSession::handleReleaseFailure()
{
    if (!capturePending_) return;
    cardWritingTimer_.stop();
    captureTimer_.stop();
    capturePending_ = false;
    captureUncertain_ = true;
    emit captureOutcome(false);
    emit captureStateChanged(false, tr("Shutter release failed; camera state and result are unknown."));
    reportStagedFiles();
    if (!stoppingForDisconnect_) emit captureNeedsReset();
}

void SonyMediaSession::cancelCapture()
{
    if (autofocusHandle_ && !pressedHandle_ && !capturePending_) {
        const bool released = releaseAutofocus();
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Autofocus cancelled; no shutter command was sent."));
        if (!released) { captureUncertain_ = true; emit captureNeedsReset(); }
        return;
    }
    if (bulbCapture_ && capturePending_ && !bulbTimer_.active())
        emit diagnosticMessage(tr("BULB capture cancellation requested while waiting for image transfer; result is unknown."));
    if (bulbTimer_.active()) {
        bulbTimer_.cancel();
    } else if (capturePending_) {
        cardWritingTimer_.stop();
        releasePressedShutter();
        if (capturePending_) {
            captureTimer_.stop();
            capturePending_ = false;
            captureUncertain_ = true;
            emit captureOutcome(false);
            emit captureStateChanged(false, tr("Capture stopped; its result is unknown."));
            reportStagedFiles();
            emit captureNeedsReset();
        }
    }
}

void SonyMediaSession::transferCompleted(const QString &filename, CrInt32u type)
{
    // The SDK also uses this callback for settings files; 0xffffffff denotes
    // a capture image. Leave originals untouched and display only readable JPEG.
    if (type != 0xffffffffu || filename.isEmpty()) return;
    const QFileInfo input(filename);
    QString path;
    if (input.isAbsolute()) {
        path = input.absoluteFilePath();
    } else {
        // A delayed callback can arrive after a later capture has selected a
        // different folder. Never silently attribute an ambiguous name.
        for (const QString &directory : transferDirectories_) {
            const QString candidate = QDir(directory).absoluteFilePath(filename);
            if (QFileInfo::exists(candidate)) {
                if (!path.isEmpty()) {
                    emit errorOccurred(tr("Cannot determine which capture contains transferred file %1.").arg(filename));
                    return;
                }
                path = candidate;
            }
        }
        if (path.isEmpty()) {
            emit errorOccurred(tr("The transferred file could not be located: %1").arg(filename));
            return;
        }
    }
    if (!QFileInfo(path).isFile()) {
        emit errorOccurred(tr("The transferred file could not be located: %1").arg(path));
        return;
    }
    emit diagnosticMessage((handOff_ ? tr("Temporary SDK filename: %1")
                                    : tr("SDK-provided transfer filename: %1")).arg(QFileInfo(path).fileName()));
    if (handOff_) emit diagnosticMessage(tr("SDK download located at %1 (%2 bytes).").arg(path).arg(QFileInfo(path).size()));
    const QString suffix = normalizedExtension(QFileInfo(path).suffix());
    if (capturePending_ && QFileInfo(path).absolutePath() == pendingDirectory_
        && expectedExtensions_.contains(suffix)) {
        if (bulbCapture_) emit diagnosticMessage(tr("BULB transfer callback received: %1.").arg(QFileInfo(path).fileName()));
        receivedExtensions_.insert(suffix);
        receivedFiles_.insert(suffix, path);
        if (handOff_ && cardRequired_ && (!cardCaptured_ || !cardReady_))
            emit diagnosticMessage(tr("Download pending camera recording confirmation (captured=%1, ready=%2).")
                                   .arg(cardCaptured_).arg(cardReady_));
        finishIfTransfersComplete();
        return;
    }
    if (transferDirectories_.contains(QFileInfo(path).absolutePath())) {
        emit errorOccurred(tr("Unmatched image transfer retained for recovery: %1").arg(path));
        return;
    }
    // Other image callbacks are not evidence that the current capture finished.
    emit fileTransferred(path);
}

void SonyMediaSession::finishIfTransfersComplete()
{
    if (!capturePending_ || pressedHandle_ || (cardRequired_ && (!cardCaptured_ || !cardReady_))
        || expectedExtensions_.isEmpty() || !receivedExtensions_.contains(expectedExtensions_)) return;
    captureTimer_.stop();
    cardWritingTimer_.stop();
    capturePending_ = false;
    bool hostSaved = false;
    if (cameraOnly_ || handOff_) {
        // Download completion is necessary but an empty or missing file cannot
        // confirm a transfer. Never remove other files in this staging folder.
        hostSaved = true;
        for (const auto &path : receivedFiles_) {
            const QFileInfo file(path);
            if (!file.isFile() || file.isSymLink() || file.size() <= 0 || file.absolutePath() != pendingDirectory_) {
                if (handOff_) emit diagnosticMessage(tr("Rejected missing, empty or unexpected transfer: %1").arg(path));
                hostSaved = false;
                break;
            }
            QFile transfer(path);
            qint64 bytesRead = 0;
            if (!transfer.open(QIODevice::ReadOnly)) {
                if (handOff_) emit diagnosticMessage(tr("Cannot open %1: %2").arg(path, transfer.errorString()));
                hostSaved = false;
                break;
            }
            while (bytesRead < file.size()) {
                const QByteArray bytes = transfer.read(qMin(qint64(1024 * 1024), file.size() - bytesRead));
                if (bytes.isEmpty()) { hostSaved = false; break; }
                bytesRead += bytes.size();
            }
            if (transfer.error() != QFileDevice::NoError || bytesRead != file.size() || transfer.size() != file.size()) hostSaved = false;
            if (handOff_) {
                emit diagnosticMessage(tr("INDI transfer verification read %1/%2 bytes from %3. %4")
                    .arg(bytesRead).arg(file.size()).arg(path, hostSaved ? tr("Complete.") :
                         transfer.error() == QFileDevice::NoError ? tr("Short read or size changed.") : transfer.errorString()));
            }
            if (!hostSaved) break;
        }
        // A client owns exactly the verified file, never an arbitrary SDK
        // callback or the whole staging directory. Keep failed transfers.
        if (hostSaved && handOff_) {
            transferDirectories_.removeAll(pendingDirectory_);
            // The INDI client requests a single RAW or JPEG. Hand the decoder
            // the retained path, including on a later FITS or delivery failure.
            for (const auto &path : receivedFiles_) emit verifiedTransfer(retainClientOriginal(path));
        } else if (hostSaved) {
            for (const auto &path : receivedFiles_) {
                if (!QFile::remove(path)) { hostSaved = false; break; }
            }
        }
        if (hostSaved && !handOff_) {
            QDir().rmdir(pendingDirectory_);
            transferDirectories_.removeAll(pendingDirectory_);
            emit diagnosticMessage(tr("Temporary camera-only transfer callback and complete local read verified; removed temporary file. Camera card file was not independently read back."));
        } else if (!hostSaved) {
            emit errorOccurred(tr("The temporary transfer could not be verified or removed. Files remain for recovery at %1.").arg(pendingDirectory_));
        }
    } else {
        hostSaved = organizeCompletedFiles();
    }
    // The SDK documents an image saved to camera memory; this event carries
    // neither a capture ID nor independent SD-card file readback.
    const bool success = hostSaved;
    if (bulbCapture_) emit diagnosticMessage(success
        ? (cameraOnly_ ? tr("BULB capture event received from camera; card-file readback is unavailable.")
                       : tr("BULB transfer complete; all expected files were verified and saved."))
        : tr("BULB transfer finalization failed; capture outcome is not successful."));
    emit captureOutcome(success);
    emit captureStateChanged(false, success ?
                             (cameraOnly_ ? tr("Camera reports capture complete.") : tr("Capture files saved.")) :
                             tr("Capture transfer could not be finalized; staged files were retained."));
}

void SonyMediaSession::stopForDisconnect()
{
    stoppingForDisconnect_ = true;
    cardWritingTimer_.stop();
    cardWritingKnown_[0] = cardWritingKnown_[1] = false;
    stopLiveView();
    bulbTimer_.cancel();
    const bool wasWaitingForAutofocus = autofocusHandle_ && !pressedHandle_ && !capturePending_;
    releasePressedShutter();
    releaseAutofocus();
    if (wasWaitingForAutofocus) {
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Autofocus interrupted; no shutter command was sent."));
    }
    if (capturePending_) {
        captureTimer_.stop();
        capturePending_ = false;
        emit captureOutcome(false);
        emit captureStateChanged(false, tr("Capture interrupted; its result is unknown."));
        reportStagedFiles();
    }
    stoppingForDisconnect_ = false;
    captureUncertain_ = false;
}

void SonyMediaSession::reportStagedFiles()
{
    if (!pendingDirectory_.isEmpty()
        && !QDir(pendingDirectory_).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty()) {
        emit errorOccurred(tr("Incomplete capture files remain for recovery at %1.").arg(pendingDirectory_));
    }
}

QString SonyMediaSession::retainClientOriginal(const QString &source)
{
    const QString root = QFileInfo(pendingDirectory_).absolutePath();
    const QString destination = QDir(root).filePath(pendingDate_.toString(Qt::ISODate));
    const auto keepStaged = [&](const QString &reason) {
        emit diagnosticMessage(tr("INDI naming failed (%1). Keeping verified original at %2.")
                                   .arg(reason, source));
        return source;
    };
    if (!QDir().mkpath(destination) || QFileInfo(destination).isSymLink())
        return keepStaged(tr("Cannot use recovery directory %1").arg(destination));

    const auto name = hostCaptureTargetPaths({source}, destination, root, hostCaptureStatePath(root),
                                             pendingFrameType_);
    if (!name.error.isEmpty() || name.targets.size() != 1) return keepStaged(name.error);
    const QString target = name.targets.first();
    QFile original(source);
    if (!original.rename(target)) return keepStaged(original.errorString());
    QDir().rmdir(pendingDirectory_); // Empty SDK directory only.
    emit diagnosticMessage(tr("INDI retained original: %1 (%2).").arg(target,
        name.stem == QFileInfo(source).completeBaseName() ? tr("SDK stem preserved") : tr("persistent host number")));
    return target;
}

bool SonyMediaSession::organizeCompletedFiles()
{
    const QString destination = QDir(pendingDestination_).filePath(pendingDate_.toString(Qt::ISODate));
    if (!QDir().mkpath(destination)) {
        emit errorOccurred(tr("Could not create the date directory: %1. Staged files remain at %2.")
                           .arg(destination, pendingDirectory_));
        return false;
    }
    // Serialize our own scan/copy transactions across AstroSony processes.
    // The copy operation still independently refuses to overwrite a target.
    const QString lockBase = hostCaptureStatePath(pendingDestination_);
    if (lockBase.isEmpty() || !QDir().mkpath(QFileInfo(lockBase).absolutePath())) {
        emit errorOccurred(tr("Could not prepare the capture filename lock. Staged files remain at %1.")
                               .arg(pendingDirectory_));
        return false;
    }
    QLockFile finalizationLock(lockBase + QStringLiteral(".finalize.lock"));
    finalizationLock.setStaleLockTime(0);
    if (!finalizationLock.tryLock(5000)) {
        emit errorOccurred(tr("Could not lock the capture destination. Staged files remain at %1.")
                               .arg(pendingDirectory_));
        return false;
    }
    // The shared index preserves RAW/JPEG pairing. QFile::copy still refuses
    // to overwrite if another process creates a file after this check.
    QStringList targets;
    if (cardRequired_) {
        // Keep the SDK-provided name for a camera-and-computer transfer.
        targets = captureTargetPaths(receivedFiles_.values(), destination, pendingFrameType_);
    } else {
        // The SDK host-only transfer name can restart on every connection. An
        // advancing SDK number remains unchanged; reserve a persistent host
        // number if the SDK name would move backwards or collide.
        const QString statePath = hostCaptureStatePath(pendingDestination_);
        const auto name = hostCaptureTargetPaths(receivedFiles_.values(), destination,
                                                 pendingDestination_, statePath, pendingFrameType_);
        if (!name.error.isEmpty()) {
            emit errorOccurred(tr("Host filename allocation failed: %1 Staged files remain at %2.")
                                   .arg(name.error, pendingDirectory_));
            return false;
        }
        targets = name.targets;
        const QString sdkStem = QFileInfo(receivedFiles_.first()).completeBaseName();
        emit diagnosticMessage(!name.reserved
            ? tr("SDK filename stem %1 retained; persistent host numbering is unavailable for this name.").arg(sdkStem)
            : name.stem == sdkStem
            ? tr("SDK filename stem %1 retained; host numbering reservation recorded.").arg(sdkStem)
            : tr("Host-generated filename stem %1 (SDK transfer stem: %2).").arg(name.stem, sdkStem));
    }
    if (targets.size() != receivedFiles_.size()) {
        emit errorOccurred(tr("No available filename was found. Staged files remain at %1.").arg(pendingDirectory_));
        return false;
    }
    int i = 0;
    for (const QString &source : receivedFiles_) {
        const QString target = targets.at(i++);
        if (!QFile::copy(source, target)) {
            emit errorOccurred(tr("Could not copy %1 without overwriting an existing file. Staged files remain at %2; earlier copies may remain in the destination.")
                               .arg(source, pendingDirectory_));
            return false;
        }
        QFile original(source), copy(target);
        bool matches = original.open(QIODevice::ReadOnly) && copy.open(QIODevice::ReadOnly)
                       && original.size() > 0 && original.size() == copy.size();
        while (matches && !original.atEnd()) {
            const QByteArray bytes = original.read(1024 * 1024);
            if (bytes.isEmpty() || copy.read(bytes.size()) != bytes) matches = false;
        }
        if (!matches || original.error() != QFileDevice::NoError || copy.error() != QFileDevice::NoError) {
            original.close(); copy.close();
            emit errorOccurred(tr("Copy verification failed for %1. Staged files remain at %2; unverified copies may remain in the destination.")
                                   .arg(target, pendingDirectory_));
            return false;
        }
    }
    int sourceIndex = 0;
    for (const auto &source : receivedFiles_) {
        emit diagnosticMessage(tr("Saved filename: %1 (SDK filename: %2)")
                               .arg(QFileInfo(targets.at(sourceIndex++)).fileName(),
                                    QFileInfo(source).fileName()));
        QFile::remove(source);
    }
    QDir().rmdir(pendingDirectory_); // Never remove unknown or incomplete files.
    transferDirectories_.removeAll(pendingDirectory_);
    for (const auto &target : targets) emit fileTransferred(target);
    return true;
}

void SonyMediaSession::reportError(const SonyMedia::Result &result)
{
    if (!result.problem.isEmpty()) {
        emit errorOccurred(result.operation + QStringLiteral(": ") + result.problem);
    } else {
        emit errorOccurred(tr("%1 failed (SDK 0x%2).")
                           .arg(result.operation).arg(static_cast<quint32>(result.sdkError), 8, 16, QLatin1Char('0')));
    }
}

} // namespace AstroSony
