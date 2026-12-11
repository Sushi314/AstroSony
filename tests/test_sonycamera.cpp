#include "core/sonycamera.h"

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
};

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
        QTRY_VERIFY(FakeCalls() & 8);
        QCOMPARE(state.size(), 0);
        QCOMPARE(FakeCalls() & 64, 0);
        FakeDisconnected();
        QTRY_VERIFY(FakeCalls() & 64);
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

QTEST_GUILESS_MAIN(SonyCameraTest)
#include "test_sonycamera.moc"
