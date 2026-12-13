#include "core/sonymedia.h"
#include "core/sonymediasession.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeMediaImage(const unsigned char *, int);
extern "C" __declspec(dllimport) void FakeMediaError(int);
extern "C" __declspec(dllimport) void FakeMediaDownBehavior(int, int);
extern "C" __declspec(dllimport) void FakeMediaUpError(int);
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeMediaUp();
extern "C" __declspec(dllimport) int FakeMediaSave();
extern "C" __declspec(dllimport) int FakeMediaSaveNumber();
extern "C" __declspec(dllimport) bool FakeMediaSaveAutomaticPrefix();
extern "C" __declspec(dllimport) void FakePropertyReset();
extern "C" __declspec(dllimport) void FakePropertyGetError(bool);
extern "C" __declspec(dllimport) void FakeCard(int, int, int);
extern "C" __declspec(dllimport) void FakeCardWriting(int, int);
extern "C" __declspec(dllimport) void FakeAutofocus(int, int, int, int);
extern "C" __declspec(dllimport) void FakeFocusIndication(int);
extern "C" __declspec(dllimport) int FakeS1Writes();
extern "C" __declspec(dllimport) int FakeS1Value();

static bool supplyTemporaryRaw(AstroSony::SonyMediaSession &session)
{
    QFile file(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW")));
    if (!file.open(QIODevice::WriteOnly) || file.write("raw", 3) != 3) return false;
    file.close();
    session.transferCompleted(file.fileName(), 0xffffffffu);
    return true;
}

class TestSonyMedia : public QObject {
    Q_OBJECT
private slots:
    void init() { FakeReset(); FakePropertyReset(); }
    void readsFrame();
    void preservesSdkErrors();
    void rejectsInvalidDirectory();
    void saveDirectoryUsesCameraNaming();
    void reconnectPreservesSdkFilenames();
    void captureReleasesShutter();
    void disconnectReleasesShutter();
    void timeoutKeepsCaptureLocked();
    void framesAreBounded();
    void transferDoesNotAlterOriginals();
    void jpegExtensionEquivalent();
    void pairedFilesUseExposureDateAndCollisionSuffix();
    void incompleteTransferKeepsOriginal();
    void bulbTimingAndCancellation();
    void bulbDisconnectReleases();
    void failedFinalizationRetainsSource();
    void failedDownAttemptsRelease();
    void bulbIncludesDownLatency();
    void bulbDiagnosticsAndTransferCompletion();
    void overlappingCaptureIsRejectedSeparately();
    void autofocusWaitsAndReleases();
    void autofocusCanCancelSafely();
    void autofocusReleasePriority();
    void autofocusDisconnect();
    void autofocusFailureDoesNotDisconnect();
    void focusReadFailureDoesNotReleaseShutter();
    void cardOnlyRequiresNotification();
    void temporaryPairIncompleteIsRecoverable();
    void hostAndCardRequireBoth();
    void cameraEventDoesNotPrematurelyEndExposure();
    void cameraOnlySupportsThousandCaptures();
    void dualDestinationSupportsRepeatedCaptures();
    void missingCameraEventKeepsDualTransfer();
    void storageFullStopsCapture();
    void cameraOnlyWaitsForSelectedCardWriting();
    void unknownCardSelectionWaitsForAllReportedSlots();
    void unavailableCardWritingRecovers();
    void omittedKnownCardWritingRecovers();
    void cardWritingReadFailureRecovers();
    void cardWritingTimeoutIsUnknown();
    void cancellingCardWritingWaitStopsPolling();
    void cardErrorDuringWritingRetainsStagedFiles();
    void finalCardShotMayUseRemainingCapacity();
    void dualTransferWaitsForCardWriting();
};

void TestSonyMedia::cameraOnlyWaitsForSelectedCardWriting()
{
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, -1, -1);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, SCRSDK::CrMediaSlotWritingState_ContentsWriting);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    // The other slot does not hold up a capture explicitly recorded on slot 1.
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, SCRSDK::CrMediaSlotWritingState_ContentsWriting);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::unknownCardSelectionWaitsForAllReportedSlots()
{
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, SCRSDK::CrMediaSlotWritingState_ContentsWriting);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, SCRSDK::CrMediaSlotWritingState_NotWriting);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::unavailableCardWritingRecovers()
{
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, -1, -1);
    FakeCardWriting(-2, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::cardWritingTimeoutIsUnknown()
{
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(70);
    QCOMPARE(outcome.count(), 0);
    auto *timeout = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(timeout);
    QVERIFY(QMetaObject::invokeMethod(timeout, "timeout"));
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.first().first().toBool());
    QCOMPARE(reset.count(), 1);
}

void TestSonyMedia::omittedKnownCardWritingRecovers()
{
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, -1, -1);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    FakeCardWriting(-1, -1); // Previously observed property vanished temporarily.
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::cardWritingReadFailureRecovers()
{
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    FakePropertyGetError(true);
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    FakePropertyGetError(false);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::cancellingCardWritingWaitStopsPolling()
{
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(70);
    session.cancelCapture();
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.first().first().toBool());
    QCOMPARE(reset.count(), 1);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 1);
}

void TestSonyMedia::cardErrorDuringWritingRetainsStagedFiles()
{
    QTemporaryDir tmp;
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, SCRSDK::CrSlotStatus_OK, 2);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy errors(&session, &AstroSony::SonyMediaSession::errorOccurred);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 0, false, false, true);
    const QString staging = session.pendingStagingDirectory();
    QFile file(QDir(staging).filePath(QStringLiteral("DSC00100.ARW")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("recoverable"), 11);
    file.close();
    session.transferCompleted(file.fileName(), 0xffffffffu);
    session.cameraCaptureCompleted();
    QTest::qWait(70);
    QCOMPARE(outcome.count(), 0);
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, SCRSDK::CrSlotStatus_NoCard, 0);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(!outcome.first().first().toBool());
    QCOMPARE(reset.count(), 1);
    QVERIFY(!errors.isEmpty());
    QVERIFY(errors.first().first().toString().contains(QStringLiteral("card slot 1")));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("recoverable"));
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 1);
}

void TestSonyMedia::finalCardShotMayUseRemainingCapacity()
{
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, SCRSDK::CrSlotStatus_OK, 1);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(70);
    FakeCard(SCRSDK::CrRecordingMedia_Slot1, SCRSDK::CrSlotStatus_OK, 0);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::dualTransferWaitsForCardWriting()
{
    QTemporaryDir tmp;
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_ContentsWriting, -1);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 0, false, false, true);
    QFile file(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00100.ARW")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("original"), 8);
    file.close();
    session.transferCompleted(file.fileName(), 0xffffffffu);
    session.cameraCaptureCompleted();
    QTest::qWait(250);
    QCOMPARE(outcome.count(), 0);
    FakeCardWriting(SCRSDK::CrMediaSlotWritingState_NotWriting, -1);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.first().first().toBool());
}

void TestSonyMedia::autofocusWaitsAndReleases()
{
    QTemporaryDir tmp;
    FakeAutofocus(SCRSDK::CrFocus_AF_S, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_AF, SCRSDK::CrFocusIndicator_Unlocked);
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(FakeS1Value(), int(SCRSDK::CrLockIndicator_Locked));
    QTest::qWait(250);
    QCOMPARE(FakeMediaDown(), 0);
    FakeFocusIndication(SCRSDK::CrFocusIndicator_Focused_AF_S);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaDown(), 1, 1000);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QCOMPARE(FakeS1Value(), int(SCRSDK::CrLockIndicator_Unlocked));
    QCOMPARE(FakeS1Writes(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::autofocusCanCancelSafely()
{
    QTemporaryDir tmp;
    FakeAutofocus(SCRSDK::CrFocus_AF_S, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_AF, SCRSDK::CrFocusIndicator_NotFocused_AF_S);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    session.cancelCapture();
    QCOMPARE(FakeMediaDown(), 0);
    QCOMPARE(FakeS1Value(), int(SCRSDK::CrLockIndicator_Unlocked));
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(reset.count(), 0);
}

void TestSonyMedia::autofocusReleasePriority()
{
    QTemporaryDir tmp;
    FakeAutofocus(SCRSDK::CrFocus_AF_C, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_Release, SCRSDK::CrFocusIndicator_NotFocused_AF_C);
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaDown(), 1, 1500);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    session.stopForDisconnect();
}

void TestSonyMedia::autofocusDisconnect()
{
    QTemporaryDir tmp;
    FakeAutofocus(SCRSDK::CrFocus_AF_C, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_AF, SCRSDK::CrFocusIndicator_NotFocused_AF_C);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    session.stopForDisconnect();
    QCOMPARE(FakeMediaDown(), 0);
    QCOMPARE(FakeS1Value(), int(SCRSDK::CrLockIndicator_Unlocked));
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.at(0).at(0).toBool());
}

void TestSonyMedia::autofocusFailureDoesNotDisconnect()
{
    QTemporaryDir tmp;
    FakeAutofocus(SCRSDK::CrFocus_AF_S, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_AF, SCRSDK::CrFocusIndicator_NotFocused_AF_S);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 6500);
    QCOMPARE(FakeMediaDown(), 0);
    QCOMPARE(FakeS1Value(), int(SCRSDK::CrLockIndicator_Unlocked));
    QCOMPARE(reset.count(), 0);
}

void TestSonyMedia::focusReadFailureDoesNotReleaseShutter()
{
    QTemporaryDir tmp;
    FakePropertyGetError(true);
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy errors(&session, &AstroSony::SonyMediaSession::errorOccurred);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.at(0).at(0).toBool());
    QCOMPARE(FakeMediaDown(), 0);
    QCOMPARE(FakeS1Writes(), 0);
    QVERIFY(errors.first().at(0).toString().contains(QStringLiteral("focus settings could not be read")));
}

void TestSonyMedia::saveDirectoryUsesCameraNaming()
{
    QTemporaryDir first, second;
    QVERIFY(first.isValid());
    QVERIFY(second.isValid());
    // Changing the transfer directory, including after reconnection, must
    // retain SDK Auto Mode rather than resetting a client-side sequence.
    for (const auto &directory : {first.path(), second.path(), first.path()}) {
        const auto result = AstroSony::SonyMedia::setSaveDirectory(1, directory);
        QCOMPARE(result.sdkError, SCRSDK::CrError_None);
        QVERIFY(result.problem.isEmpty());
        QVERIFY(FakeMediaSaveAutomaticPrefix());
        QCOMPARE(FakeMediaSaveNumber(), -1);
    }
    QCOMPARE(FakeMediaSave(), 3);
}

void TestSonyMedia::reconnectPreservesSdkFilenames()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QDate date(2026, 1, 2);
    // Separate sessions stand in for a reconnect; the fake SDK supplies the
    // names. This tests preservation, not physical camera numbering behavior.
    for (const auto &name : {QStringLiteral("DSC01295.ARW"), QStringLiteral("DSC01296.ARW")}) {
        AstroSony::SonyMediaSession session(nullptr, [date] { return date; });
        QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
        QSignalSpy log(&session, &AstroSony::SonyMediaSession::diagnosticMessage);
        session.capture(1, tmp.path(), {QStringLiteral("arw")});
        QFile original(QDir(session.pendingStagingDirectory()).filePath(name));
        QVERIFY(original.open(QIODevice::WriteOnly));
        QCOMPARE(original.write("original raw"), 12);
        original.close();
        session.transferCompleted(original.fileName(), 0xffffffffu);
        QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
        QVERIFY(outcome.first().first().toBool());
        const QString target = tmp.filePath(QStringLiteral("2026-01-02/")
                                            + QFileInfo(name).completeBaseName()
                                            + QStringLiteral("_Light.ARW"));
        QFile saved(target);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), QByteArray("original raw"));
        bool sdkNameLogged = false, targetNameLogged = false;
        for (const auto &entry : log) {
            const QString message = entry.first().toString();
            sdkNameLogged |= message.contains(QStringLiteral("SDK-provided transfer filename: ") + name);
            targetNameLogged |= message.contains(QFileInfo(target).fileName());
        }
        QVERIFY(sdkNameLogged);
        QVERIFY(targetNameLogged);
        session.stopForDisconnect();
    }
}

void TestSonyMedia::cardOnlyRequiresNotification()
{
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy transferred(&session, &AstroSony::SonyMediaSession::fileTransferred);
    session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    QCOMPARE(FakeMediaSave(), 1);
    const QString staging = session.pendingStagingDirectory();
    QVERIFY(QDir(staging).exists());
    QVERIFY(QFileInfo::exists(QDir(staging).filePath(QStringLiteral("DSC00001.ARW"))));
    session.cameraCaptureCompleted(); // can arrive before shutter Up
    QCOMPARE(outcome.count(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QVERIFY(outcome.at(0).at(0).toBool()); // SDK confirms camera-memory completion, not independent card readback.
    QVERIFY(!QDir(staging).exists());
    QCOMPARE(transferred.count(), 0); // Private files must not enter Recent captures.
}

void TestSonyMedia::temporaryPairIncompleteIsRecoverable()
{
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw"), QStringLiteral("jpg")}, 0, false, true, true);
    const QString staging = session.pendingStagingDirectory();
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted();
    QTest::qWait(70);
    QCOMPARE(outcome.count(), 0);
    session.cancelCapture();
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.first().first().toBool());
    QFile raw(QDir(staging).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("raw"));
}

void TestSonyMedia::hostAndCardRequireBoth()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 0, false, false, true);
    QFile raw(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("both.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QCOMPARE(outcome.count(), 0); // Host transfer alone does not confirm the camera event.
    session.cameraCaptureCompleted();
    QCOMPARE(outcome.count(), 1);
    QVERIFY(outcome.at(0).at(0).toBool());
}

void TestSonyMedia::cameraEventDoesNotPrematurelyEndExposure()
{
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, {}, {QStringLiteral("arw")}, 200, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted(); // Too early for a 200 ms exposure.
    QTest::qWait(170);
    QCOMPARE(outcome.count(), 0);
    session.cameraCaptureCompleted();
    QCOMPARE(outcome.count(), 1);
    QVERIFY(outcome.last().first().toBool());

    session.capture(1, {}, {QStringLiteral("arw")}, 150, true, true, true);
    QVERIFY(supplyTemporaryRaw(session));
    session.cameraCaptureCompleted(); // A captured event cannot finish a held BULB exposure.
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 2, 1000);
    QCOMPARE(outcome.count(), 1);
    session.cameraCaptureCompleted();
    QCOMPARE(outcome.count(), 2);
    QVERIFY(outcome.last().first().toBool());
}

void TestSonyMedia::cameraOnlySupportsThousandCaptures()
{
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    auto *release = session.findChild<QTimer *>(QStringLiteral("sonyShutterRelease"));
    QVERIFY(release);
    for (int i = 0; i != 1000; ++i) {
        session.capture(1, {}, {QStringLiteral("arw")}, 0, false, true, true);
    QVERIFY(supplyTemporaryRaw(session));
        QVERIFY(QMetaObject::invokeMethod(release, "timeout", Qt::DirectConnection));
        session.cameraCaptureCompleted();
        QCOMPARE(outcome.count(), 1);
        QVERIFY(outcome.first().first().toBool());
        outcome.clear();
    }
    QCOMPARE(FakeMediaDown(), 1000);
    QCOMPARE(FakeMediaUp(), 1000);
    QCOMPARE(FakeMediaSave(), 1000);
    QVERIFY(!QDir(session.pendingStagingDirectory()).exists());
}

void TestSonyMedia::dualDestinationSupportsRepeatedCaptures()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    auto *release = session.findChild<QTimer *>(QStringLiteral("sonyShutterRelease"));
    QVERIFY(release);
    for (int i = 0; i != 3; ++i) {
        session.capture(1, tmp.path(), {QStringLiteral("arw")}, 0, false, false, true);
        const QString source = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC%1.ARW").arg(i, 5, 10, QLatin1Char('0')));
        QFile raw(source);
        QVERIFY(raw.open(QIODevice::WriteOnly));
        QCOMPARE(raw.write("raw"), 3);
        raw.close();
        if (i % 2 == 0) session.cameraCaptureCompleted();
        session.transferCompleted(source, 0xffffffffu);
        QVERIFY(QMetaObject::invokeMethod(release, "timeout", Qt::DirectConnection));
        if (i % 2 != 0) session.cameraCaptureCompleted();
        QCOMPARE(outcome.count(), i + 1);
        QVERIFY(outcome.last().first().toBool());
    }
}

void TestSonyMedia::missingCameraEventKeepsDualTransfer()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 0, false, false, true);
    const QString source = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW"));
    QFile raw(source);
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("recoverable"), 11);
    raw.close();
    session.transferCompleted(source, 0xffffffffu);
    auto *release = session.findChild<QTimer *>(QStringLiteral("sonyShutterRelease"));
    auto *timeout = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(release && timeout);
    QVERIFY(QMetaObject::invokeMethod(release, "timeout", Qt::DirectConnection));
    QCOMPARE(outcome.count(), 0);
    QVERIFY(QMetaObject::invokeMethod(timeout, "timeout", Qt::DirectConnection));
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.first().first().toBool());
    QCOMPARE(reset.count(), 1);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("recoverable"));
}

void TestSonyMedia::storageFullStopsCapture()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy errors(&session, &AstroSony::SonyMediaSession::errorOccurred);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    session.cameraStorageError();
    QCOMPARE(outcome.count(), 1);
    QVERIFY(!outcome.at(0).at(0).toBool());
    QVERIFY(!errors.isEmpty());
    QVERIFY(errors.at(0).at(0).toString().contains(QStringLiteral("computer storage"), Qt::CaseInsensitive));
    QCOMPARE(FakeMediaUp(), 1);
}

static QByteArray jpeg()
{
    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG")) return {};
    return bytes;
}

void TestSonyMedia::readsFrame()
{
    const QByteArray bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    FakeMediaImage(reinterpret_cast<const unsigned char *>(bytes.constData()), static_cast<int>(bytes.size()));
    const auto frame = AstroSony::SonyMedia::readLiveFrame(1);
    QVERIFY(frame.result.ok());
    QCOMPARE(frame.jpeg, bytes);
    QCOMPARE(frame.frameNumber, 1u);
}

void TestSonyMedia::preservesSdkErrors()
{
    FakeMediaError(SCRSDK::CrError_Connect_Disconnected);
    const auto frame = AstroSony::SonyMedia::readLiveFrame(1);
    QVERIFY(!frame.result.ok());
    QCOMPARE(frame.result.sdkError, static_cast<SCRSDK::CrError>(SCRSDK::CrError_Connect_Disconnected));
    QCOMPARE(frame.result.operation, QStringLiteral("GetLiveViewImageInfo"));
}

void TestSonyMedia::rejectsInvalidDirectory()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto result = AstroSony::SonyMedia::setSaveDirectory(1, tmp.filePath(QStringLiteral("missing")));
    QVERIFY(!result.ok());
    QVERIFY(!result.problem.isEmpty());
    QCOMPARE(FakeMediaSave(), 0);
}

void TestSonyMedia::captureReleasesShutter()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(FakeMediaSave(), 1);
    QVERIFY(QDir(session.pendingStagingDirectory()).exists());
    QCOMPARE(FakeMediaDown(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QTest::qWait(100);
    QCOMPARE(FakeMediaDown(), 1);
    QCOMPARE(FakeMediaUp(), 1);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    QFile raw(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("image.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    session.capture(1, tmp.path());
    QVERIFY(QDir(session.pendingStagingDirectory()).exists());
    session.stopForDisconnect();
}

void TestSonyMedia::disconnectReleasesShutter()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    session.stopForDisconnect();
    QCOMPARE(FakeMediaUp(), 1);
    QTest::qWait(100);
    QCOMPARE(FakeMediaUp(), 1);
}

void TestSonyMedia::timeoutKeepsCaptureLocked()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy state(&session, &AstroSony::SonyMediaSession::captureStateChanged);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 180000);
    auto *timer = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(timer);
    QCOMPARE(timer->interval(), 300000);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    QCOMPARE(state.last().at(0).toBool(), false);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    session.stopForDisconnect();
    QCOMPARE(state.last().at(0).toBool(), false);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::framesAreBounded()
{
    const auto bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    FakeMediaImage(reinterpret_cast<const unsigned char *>(bytes.constData()), static_cast<int>(bytes.size()));
    AstroSony::SonyMediaSession session;
    QSignalSpy spy(&session, &AstroSony::SonyMediaSession::frameReady);
    session.startLiveView(1);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);
    QTest::qWait(250);
    QCOMPARE(spy.count(), 1);
    session.acknowledgeFrame();
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 1000);
    session.stopForDisconnect();
}

void TestSonyMedia::transferDoesNotAlterOriginals()
{
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("test.ARW"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("original"), 8);
    file.close();
    AstroSony::SonyMediaSession session;
    QSignalSpy transferred(&session, &AstroSony::SonyMediaSession::fileTransferred);
    QSignalSpy images(&session, &AstroSony::SonyMediaSession::capturedImageReady);
    session.transferCompleted(path, 0xffffffffu);
    QCOMPARE(transferred.count(), 1);
    QCOMPARE(images.count(), 0);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("original"));
}

void TestSonyMedia::jpegExtensionEquivalent()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy state(&session, &AstroSony::SonyMediaSession::captureStateChanged);
    QSignalSpy images(&session, &AstroSony::SonyMediaSession::capturedImageReady);
    session.capture(1, tmp.path(), {QStringLiteral(".JPG")});
    QCOMPARE(state.count(), 1);
    const QString path = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("image.jpeg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const auto bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    session.transferCompleted(path, 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(state.count(), 2, 1000);
    QCOMPARE(state.last().at(0).toBool(), false);
    QCOMPARE(images.count(), 0);
    session.stopForDisconnect();
}

void TestSonyMedia::pairedFilesUseExposureDateAndCollisionSuffix()
{
    QTemporaryDir tmp;
    QDate now(2025, 12, 31);
    AstroSony::SonyMediaSession session(nullptr, [&now] { return now; });
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    const QString oldDirectory = tmp.filePath(QStringLiteral("2025-12-31"));
    QVERIFY(QDir().mkpath(oldDirectory));
    QFile old(QDir(oldDirectory).filePath(QStringLiteral("DSC01262_Light.ARW")));
    QVERIFY(old.open(QIODevice::WriteOnly));
    QCOMPARE(old.write("old"), 3);
    old.close();
    session.capture(1, tmp.path(), {QStringLiteral("arw"), QStringLiteral("jpg")});
    const auto staging = session.pendingStagingDirectory();
    const auto addFile = [&staging](const QString &name, const QByteArray &contents) {
        QFile file(QDir(staging).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    };
    QVERIFY(addFile(QStringLiteral("DSC01262.ARW"), "raw bytes"));
    QVERIFY(addFile(QStringLiteral("DSC01262.JPG"), jpeg()));
    // The transfer and completion can occur on the following local day.
    now = QDate(2026, 1, 1);
    session.transferCompleted(QDir(staging).filePath(QStringLiteral("DSC01262.JPG")), 0xffffffffu);
    QCOMPARE(outcome.count(), 0);
    session.transferCompleted(QDir(staging).filePath(QStringLiteral("DSC01262.ARW")), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), true);
    QVERIFY(QFileInfo::exists(QDir(oldDirectory).filePath(QStringLiteral("DSC01263_Light.ARW"))));
    QVERIFY(QFileInfo::exists(QDir(oldDirectory).filePath(QStringLiteral("DSC01263_Light.JPG"))));
    QVERIFY(!QDir(staging).exists());
    QVERIFY(old.open(QIODevice::ReadOnly));
    QCOMPARE(old.readAll(), QByteArray("old"));
    QFile actual(QDir(oldDirectory).filePath(QStringLiteral("DSC01263_Light.ARW")));
    QVERIFY(actual.open(QIODevice::ReadOnly));
    QCOMPARE(actual.readAll(), QByteArray("raw bytes"));
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    const auto second = session.pendingStagingDirectory();
    QFile raw(QDir(second).filePath(QStringLiteral("DSC01263.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("next"), 4);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 2, 1000);
    QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("2026-01-01/DSC01264_Light.ARW"))));
    session.stopForDisconnect();
}

void TestSonyMedia::incompleteTransferKeepsOriginal()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, tmp.path(), {QStringLiteral("arw"), QStringLiteral("jpg")});
    const auto staging = session.pendingStagingDirectory();
    QFile raw(QDir(staging).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("recoverable"), 11);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QCOMPARE(outcome.count(), 0);
    session.stopForDisconnect();
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("recoverable"));
}

void TestSonyMedia::bulbTimingAndCancellation()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy progress(&session, &AstroSony::SonyMediaSession::exposureProgress);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 500, true);
    QCOMPARE(FakeMediaDown(), 1);
    QVERIFY(session.bulbActive());
    QTest::qWait(120);
    QCOMPARE(FakeMediaUp(), 0);
    QVERIFY(progress.count() >= 1);
    session.cancelCapture();
    QCOMPARE(FakeMediaUp(), 1);
    QVERIFY(!session.bulbActive());
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 1);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 200, true);
    QCOMPARE(FakeMediaDown(), 1); // Unknown camera state requires a disconnect.
    session.stopForDisconnect();
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 200, true);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 2, 1500);
    QVERIFY(!session.bulbActive());
    session.stopForDisconnect();
}

void TestSonyMedia::bulbDisconnectReleases()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 60000, true);
    session.stopForDisconnect();
    QCOMPARE(FakeMediaUp(), 1);
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 0);
    QTest::qWait(150);
    QCOMPARE(FakeMediaUp(), 1);
}

void TestSonyMedia::failedFinalizationRetainsSource()
{
    QTemporaryDir tmp;
    const QString destination = tmp.filePath(QStringLiteral("destination"));
    QVERIFY(QDir().mkpath(destination));
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, destination, {QStringLiteral("arw")});
    const QString source = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW"));
    QFile raw(source);
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("recoverable"), 11);
    raw.close();
    QVERIFY(QDir().rmdir(destination));
    QFile blocker(destination);
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    QCOMPARE(blocker.write("existing"), 8);
    blocker.close();
    session.transferCompleted(source, 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), false);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("recoverable"));
    QVERIFY(blocker.open(QIODevice::ReadOnly));
    QCOMPARE(blocker.readAll(), QByteArray("existing"));
    session.stopForDisconnect();
}

void TestSonyMedia::failedDownAttemptsRelease()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy diagnostics(&session, &AstroSony::SonyMediaSession::diagnosticMessage);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    FakeMediaDownBehavior(SCRSDK::CrError_Connect_Disconnected, 0);
    FakeMediaUpError(SCRSDK::CrError_Connect_Disconnected);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 1000, true);
    QCOMPARE(FakeMediaDown(), 1);
    QCOMPARE(FakeMediaUp(), 1);
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 1);
    QVERIFY(diagnostics.count() >= 6);
    bool downLogged = false, upLogged = false;
    for (const auto &record : diagnostics) {
        downLogged |= record.first().toString().contains(QStringLiteral("Down"));
        upLogged |= record.first().toString().contains(QStringLiteral("Up"));
    }
    QVERIFY(downLogged);
    QVERIFY(upLogged);
    session.stopForDisconnect();
}

void TestSonyMedia::bulbDiagnosticsAndTransferCompletion()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy diagnostics(&session, &AstroSony::SonyMediaSession::diagnosticMessage);
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    const auto hasMessage = [&diagnostics](const QString &fragment) {
        for (const auto &record : diagnostics) {
            if (record.first().toString().contains(fragment)) return true;
        }
        return false;
    };

    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 100, true);
    auto *timeout = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(timeout);
    QCOMPARE(timeout->interval(), 120200); // Exposure, possible in-camera dark frame, transfer allowance.
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1500);
    QCOMPARE(outcome.count(), 0); // An accepted Up alone never proves transfer completion.
    QVERIFY(hasMessage(QStringLiteral("requested duration: 100 ms")));
    QVERIFY(hasMessage(QStringLiteral("exposure start")));
    QVERIFY(hasMessage(QStringLiteral("shutter Down returned 0x00000000")));
    QVERIFY(hasMessage(QStringLiteral("shutter Up returned 0x00000000")));
    QVERIFY(hasMessage(QStringLiteral("command interval")));
    QVERIFY(!hasMessage(QStringLiteral("transfer complete")));

    QFile raw(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QCOMPARE(outcome.count(), 1);
    QVERIFY(outcome.first().first().toBool());
    QVERIFY(hasMessage(QStringLiteral("transfer callback received")));
    QVERIFY(hasMessage(QStringLiteral("transfer complete")));

    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 600000, true);
    QCOMPARE(timeout->interval(), 1320000);
    session.cancelCapture();
    QVERIFY(hasMessage(QStringLiteral("cancellation requested")));
    QCOMPARE(outcome.count(), 2);
    QVERIFY(!outcome.last().first().toBool());
    session.stopForDisconnect();
}

void TestSonyMedia::bulbIncludesDownLatency()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy progress(&session, &AstroSony::SonyMediaSession::exposureProgress);
    FakeMediaDownBehavior(0, 400);
    QElapsedTimer clock;
    clock.start();
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 600, true);
    QCOMPARE(FakeMediaUp(), 0);
    QVERIFY(!progress.isEmpty());
    QVERIFY(progress.first().at(0).toLongLong() >= 350);
    QTest::qWait(350);
    QCOMPARE(FakeMediaUp(), 1);
    QVERIFY(clock.elapsed() >= 600);
    session.stopForDisconnect();

    // If the synchronous SDK call itself exceeds the duration, Up is sent
    // as soon as that call returns, not after an additional full duration.
    FakeMediaDownBehavior(0, 200);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 100, true);
    QCOMPARE(FakeMediaUp(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::overlappingCaptureIsRejectedSeparately()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy rejected(&session, &AstroSony::SonyMediaSession::captureRejected);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    const auto staging = session.pendingStagingDirectory();
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(rejected.count(), 1);
    QCOMPARE(outcome.count(), 0);
    QCOMPARE(FakeMediaDown(), 1);
    QFile raw(QDir(staging).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("image"), 5);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), true);
    session.stopForDisconnect();
}

QTEST_GUILESS_MAIN(TestSonyMedia)
#include "test_sonymedia.moc"
