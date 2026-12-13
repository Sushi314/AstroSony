#include "core/sonycamera.h"
#include <CameraRemote_SDK.h>

#include <QSignalSpy>
#include <QtTest>
#include <thread>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeSetInitFailure();
extern "C" __declspec(dllimport) void FakeSetConnectFailure();
extern "C" __declspec(dllimport) void FakeSetNoCameras();
extern "C" __declspec(dllimport) int FakeCalls();
extern "C" __declspec(dllimport) bool FakeSameReleaseThread();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnected();
extern "C" __declspec(dllimport) void FakeError();
extern "C" __declspec(dllimport) void FakeSetCameraPresent(bool);
extern "C" __declspec(dllimport) void FakeSetOtherCamera(bool);
extern "C" __declspec(dllimport) void FakeSetDuplicateCamera(bool);
extern "C" __declspec(dllimport) void FakeSetLateConnectedOnRelease(bool);
extern "C" __declspec(dllimport) int FakeEnumCount();
extern "C" __declspec(dllimport) int FakeConnectCount();
extern "C" __declspec(dllimport) int FakeDisconnectCount();
extern "C" __declspec(dllimport) int FakeReleaseCount();
extern "C" __declspec(dllimport) bool FakeReconnectEnabled();
extern "C" __declspec(dllimport) void FakeDisconnectedCode(unsigned int);
extern "C" __declspec(dllimport) void FakeErrorCode(unsigned int);
extern "C" __declspec(dllimport) void FakeWarningCode(unsigned int);
extern "C" __declspec(dllimport) void FakePropertyReset();
extern "C" __declspec(dllimport) void FakePropertyFileType(unsigned int);
extern "C" __declspec(dllimport) void FakeStorage(int, int, int);
extern "C" __declspec(dllimport) void FakeAutofocus(int, int, int, int);
extern "C" __declspec(dllimport) int FakeS1Writes();
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeMediaUp();
extern "C" __declspec(dllimport) int FakeMediaSave();

using namespace AstroSony;

class SonyCameraTest : public QObject {
    Q_OBJECT
private slots:
    void initializationFailure();
    void emptyDiscovery();
    void connectionAndCleanup();
    void connectionFailure();
    void asynchronousError();
    void shutdownWhileConnected();
    void shutdownWhileConnecting();
    void unplugAndReconnectSameCamera();
    void cancelAutomaticReconnect();
    void shutdownWhileWaitingForCamera();
    void intentionalDisconnectDoesNotReconnect();
    void connectionTimeoutWithoutCallback();
    void errorWithoutDisconnectCallback();
    void disconnectTimeoutWithoutCallback();
    void repeatedConnectionCycles();
    void cameraOnlyUsesCapturedEvent();
};

// Retry and timeout intervals are short here to exercise timers without
// waiting for real hardware. Production uses longer, camera-friendly values.
static constexpr int retryMs = 75;
static constexpr int connectionTimeoutMs = 300;
static constexpr int disconnectTimeoutMs = 150;

void SonyCameraTest::cameraOnlyUsesCapturedEvent()
{
    FakeReset(); FakePropertyReset();
    FakeStorage(2, 1, 7);
    FakePropertyFileType(1);
    FakeAutofocus(SCRSDK::CrFocus_AF_S, SCRSDK::CrAFWithShutter_On,
                  SCRSDK::CrPrioritySetInAF_AF, SCRSDK::CrFocusIndicator_Focused_AF_S);
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy outcome(&camera, &SonyCamera::captureOutcome);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    camera.discover(); QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.first().at(0)).first().id);
    QTRY_VERIFY(FakeCalls() & 4); FakeConnected(); QTRY_VERIFY(!settings.isEmpty());
    camera.captureToDirectory(QString());
    QTRY_COMPARE(FakeMediaDown(), 1);
    QTRY_COMPARE(FakeMediaUp(), 1);
    QCOMPARE(outcome.size(), 0);
    FakeWarningCode(SCRSDK::CrNotify_Captured_Event);
    QTest::qWait(150);
    QCOMPARE(outcome.size(), 0); // The camera event alone cannot complete the temporary transfer.
    QCOMPARE(FakeMediaSave(), 1);
    QCOMPARE(FakeS1Writes(), 2);
    camera.cancelCapture(); QTRY_COMPARE(outcome.size(), 1);
    QVERIFY(!outcome.first().at(0).toBool());
    QTRY_VERIFY(FakeCalls() & 8); FakeDisconnected();
}

void SonyCameraTest::initializationFailure()
{
    FakeReset(); FakeSetInitFailure();
    {
        SonyCamera camera;
        QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        camera.discover();
        QTRY_COMPARE(errors.size(), 1);
        QTRY_COMPARE(found.size(), 1);
        QVERIFY(qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).isEmpty());
    }
    QCOMPARE(FakeCalls() & 128, 0); // No Release after failed Init.
}

void SonyCameraTest::emptyDiscovery()
{
    FakeReset(); FakeSetNoCameras();
    {
        SonyCamera camera;
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        camera.discover();
        QTRY_COMPARE(found.size(), 1);
        QVERIFY(qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).isEmpty());
    }
    QVERIFY(FakeCalls() & 128);
    QVERIFY(FakeSameReleaseThread());
}

void SonyCameraTest::connectionAndCleanup()
{
    FakeReset();
    {
        SonyCamera camera;
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        QSignalSpy state(&camera, &CameraBackend::connectionChanged);
        camera.discover();
        QTRY_COMPARE(found.size(), 1);
        const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
        QCOMPARE(cameras.size(), 1);
        QVERIFY(!cameras[0].simulated);
        QVERIFY(cameras[0].name.contains(QStringLiteral("Fake Sony")));
        camera.connectCamera(cameras[0].id);
        QTRY_VERIFY(FakeCalls() & 4);
        QCOMPARE(state.size(), 0); // Request acceptance is not connection.
        FakeConnected();
        QTRY_COMPARE(state.size(), 1);
        QCOMPARE(state.at(0).at(0).toBool(), true);
        camera.disconnectCamera();
        QTRY_VERIFY(FakeCalls() & 8);
        QCOMPARE(FakeCalls() & 64, 0); // Device remains alive until callback.
        FakeDisconnected();
        QTRY_COMPARE(state.size(), 2);
        QCOMPARE(state.at(1).at(0).toBool(), false);
        QTRY_VERIFY(FakeCalls() & 64);
        QCOMPARE(FakeCalls() & 256, 0);
    }
    QVERIFY(FakeCalls() & 128);
    QVERIFY(FakeSameReleaseThread());
}

void SonyCameraTest::connectionFailure()
{
    FakeReset(); FakeSetConnectFailure();
    {
        SonyCamera camera;
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
        QSignalSpy state(&camera, &CameraBackend::connectionChanged);
        QSignalSpy busy(&camera, &SonyCamera::operationBusyChanged);
        camera.discover();
        QTRY_COMPARE(found.size(), 1);
        const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
        QCOMPARE(cameras.size(), 1);
        camera.connectCamera(cameras[0].id);
        QTRY_COMPARE(errors.size(), 1);
        QTRY_VERIFY(!busy.isEmpty() && !busy.last().at(0).toBool());
        QCOMPARE(state.size(), 0);
    }
    QVERIFY(FakeCalls() & 128);
}

void SonyCameraTest::asynchronousError()
{
    FakeReset();
    {
        SonyCamera camera;
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
        QSignalSpy state(&camera, &CameraBackend::connectionChanged);
        camera.discover();
        QTRY_COMPARE(found.size(), 1);
        const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
        QCOMPARE(cameras.size(), 1);
        camera.connectCamera(cameras[0].id);
        QTRY_VERIFY(FakeCalls() & 4);
        FakeError();
        QTRY_COMPARE(errors.size(), 1);
        QTRY_VERIFY(FakeCalls() & 64);
        QCOMPARE(state.size(), 0);
        QCOMPARE(FakeCalls() & 8, 0); // OnError terminates a failed connection.
        QCOMPARE(FakeCalls() & 256, 0);
    }
    QVERIFY(FakeCalls() & 128);
}

void SonyCameraTest::shutdownWhileConnected()
{
    FakeReset();
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
    QCOMPARE(cameras.size(), 1);
    camera.connectCamera(cameras[0].id);
    QTRY_VERIFY(FakeCalls() & 4);
    std::thread connected(FakeConnected); connected.join();
    QTRY_COMPARE(state.size(), 1);
    camera.beginShutdown();
    QTRY_VERIFY(FakeCalls() & 8);
    QCOMPARE(finished.size(), 0);
    QCOMPARE(FakeCalls() & (64 | 128), 0);
    std::thread disconnected(FakeDisconnected); disconnected.join();
    QTRY_COMPARE(finished.size(), 1);
    QVERIFY(FakeCalls() & 64);
    QVERIFY(FakeCalls() & 128);
    QCOMPARE(FakeCalls() & 256, 0);
    QVERIFY(FakeSameReleaseThread());
}

void SonyCameraTest::shutdownWhileConnecting()
{
    FakeReset();
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
    QCOMPARE(cameras.size(), 1);
    camera.connectCamera(cameras[0].id);
    QTRY_VERIFY(FakeCalls() & 4);
    camera.beginShutdown();
    // Posted to the worker after the shutdown request; the camera must never
    // be reported connected to the user while the window is closing.
    std::thread connected(FakeConnected); connected.join();
    QTRY_VERIFY(FakeCalls() & 8);
    QCOMPARE(state.size(), 0);
    QCOMPARE(finished.size(), 0);
    QCOMPARE(FakeCalls() & (64 | 128), 0);
    std::thread disconnected(FakeDisconnected); disconnected.join();
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(FakeCalls() & 256, 0);
    QVERIFY(FakeSameReleaseThread());
}

void SonyCameraTest::unplugAndReconnectSameCamera()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy reconnecting(&camera, &SonyCamera::reconnectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0));
    QCOMPARE(cameras.size(), 1);
    camera.connectCamera(cameras[0].id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    QVERIFY(!FakeReconnectEnabled()); // Only AstroSony manages retries.
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    QVERIFY(state.last().at(0).toBool());

    FakeSetCameraPresent(false);
    FakeSetLateConnectedOnRelease(true);
    FakeDisconnectedCode(0x8207); // CrError_Connect_Disconnected
    QTRY_COMPARE(FakeReleaseCount(), 1);
    QTRY_VERIFY(!state.last().at(0).toBool());
    QTRY_VERIFY(!reconnecting.isEmpty() && reconnecting.last().at(0).toBool());
    QTRY_VERIFY(FakeEnumCount() >= 2);
    QCOMPARE(FakeConnectCount(), 1);
    QCOMPARE(state.size(), 2); // Late callback from the released generation is ignored.

    // Another Sony USB camera must not be selected automatically.
    FakeSetOtherCamera(true);
    FakeSetCameraPresent(true);
    const int priorEnumerations = FakeEnumCount();
    QTRY_VERIFY(FakeEnumCount() >= priorEnumerations + 2);
    QCOMPARE(FakeConnectCount(), 1);
    FakeSetDuplicateCamera(true);
    FakeSetOtherCamera(false);
    const int ambiguousEnumerations = FakeEnumCount();
    QTRY_VERIFY(FakeEnumCount() >= ambiguousEnumerations + 2);
    QCOMPARE(FakeConnectCount(), 1); // Duplicate IDs cannot identify one device safely.
    FakeSetDuplicateCamera(false);
    QTRY_COMPARE(FakeConnectCount(), 2);
    FakeConnected();
    QTRY_COMPARE(state.size(), 3);
    QVERIFY(state.last().at(0).toBool());
    QTRY_VERIFY(!reconnecting.last().at(0).toBool());

    camera.beginShutdown();
    QTRY_VERIFY(FakeDisconnectCount() >= 1);
    FakeDisconnected();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::cancelAutomaticReconnect()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy reconnecting(&camera, &SonyCamera::reconnectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    FakeSetCameraPresent(false);
    FakeDisconnectedCode(0x8207);
    QTRY_VERIFY(!reconnecting.isEmpty() && reconnecting.last().at(0).toBool());
    camera.disconnectCamera(); // Cancel automatic retries.
    QTRY_VERIFY(!reconnecting.last().at(0).toBool());
    QTest::qWait(2 * retryMs); // Allow any already queued retry to drain.
    const int enumerations = FakeEnumCount();
    FakeSetCameraPresent(true);
    QTest::qWait(3 * retryMs);
    QCOMPARE(FakeEnumCount(), enumerations);
    QCOMPARE(FakeConnectCount(), 1);
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::shutdownWhileWaitingForCamera()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy reconnecting(&camera, &SonyCamera::reconnectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    FakeSetCameraPresent(false);
    FakeDisconnectedCode(0x8207);
    QTRY_VERIFY(!reconnecting.isEmpty() && reconnecting.last().at(0).toBool());
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(FakeConnectCount(), 1);
    QVERIFY(FakeSameReleaseThread());
}

void SonyCameraTest::intentionalDisconnectDoesNotReconnect()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    camera.disconnectCamera();
    QTRY_COMPARE(FakeDisconnectCount(), 1);
    FakeDisconnected();
    QTRY_COMPARE(FakeReleaseCount(), 1);
    QTest::qWait(3 * retryMs);
    QCOMPARE(FakeConnectCount(), 1);
    QCOMPARE(FakeEnumCount(), 1);
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::connectionTimeoutWithoutCallback()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy busy(&camera, &SonyCamera::operationBusyChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto id = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id;
    camera.connectCamera(id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!busy.isEmpty() && !busy.last().at(0).toBool(), 1500);
    QCOMPARE(state.size(), 0);
    QCOMPARE(FakeReleaseCount(), 0); // Retain SDK ownership without a terminal callback.
    camera.connectCamera(id);
    QTest::qWait(2 * retryMs);
    QCOMPARE(FakeConnectCount(), 1); // Never start overlapping SDK connections.
    FakeConnected(); // A late callback must be cleaned up, not shown as success.
    QTRY_COMPARE(FakeDisconnectCount(), 1);
    QCOMPARE(state.size(), 0);
    FakeDisconnected();
    QTRY_COMPARE(FakeReleaseCount(), 1);
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::errorWithoutDisconnectCallback()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy busy(&camera, &SonyCamera::operationBusyChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto id = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id;
    camera.connectCamera(id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeErrorCode(0x8208); // CrError_Connect_TimeOut, as in the hardware log.
    QTRY_COMPARE(errors.size(), 1);
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("CrError_Connect_TimeOut")));
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("0x00008208")));
    QTRY_VERIFY_WITH_TIMEOUT(!busy.isEmpty() && !busy.last().at(0).toBool(), 1500);
    QCOMPARE(state.size(), 0);
    QTRY_COMPARE(FakeReleaseCount(), 1); // No OnDisconnected is required after OnError.
    camera.connectCamera(id);
    QTRY_COMPARE(FakeConnectCount(), 2);
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    camera.beginShutdown();
    QTRY_COMPARE(FakeDisconnectCount(), 1);
    FakeDisconnected();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::disconnectTimeoutWithoutCallback()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy busy(&camera, &SonyCamera::operationBusyChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto id = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id;
    camera.connectCamera(id);
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(state.size(), 1);
    camera.disconnectCamera();
    QTRY_COMPARE(FakeDisconnectCount(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!busy.isEmpty() && !busy.last().at(0).toBool(), 1500);
    QCOMPARE(FakeReleaseCount(), 0);
    camera.connectCamera(id);
    QTest::qWait(2 * retryMs);
    QCOMPARE(FakeConnectCount(), 1);
    FakeDisconnected();
    QTRY_COMPARE(FakeReleaseCount(), 1);
    QTest::qWait(2 * retryMs);
    QCOMPARE(FakeConnectCount(), 1); // An intentional disconnect never retries.
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
}

void SonyCameraTest::repeatedConnectionCycles()
{
    FakeReset();
    SonyCamera camera(nullptr, retryMs, connectionTimeoutMs, disconnectTimeoutMs);
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    QSignalSpy finished(&camera, &SonyCamera::shutdownFinished);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto id = qvariant_cast<QList<CameraInfo>>(found.at(0).at(0)).at(0).id;
    for (int i = 1; i <= 3; ++i) {
        camera.connectCamera(id);
        QTRY_COMPARE(FakeConnectCount(), i);
        FakeConnected();
        QTRY_COMPARE(state.size(), i * 2 - 1);
        camera.disconnectCamera();
        QTRY_COMPARE(FakeDisconnectCount(), i);
        FakeDisconnected();
        QTRY_COMPARE(FakeReleaseCount(), i);
        QTRY_COMPARE(state.size(), i * 2);
    }
    camera.beginShutdown();
    QTRY_COMPARE(finished.size(), 1);
    QCOMPARE(FakeCalls() & 256, 0);
}

QTEST_GUILESS_MAIN(SonyCameraTest)
#include "test_sonycamera.moc"
