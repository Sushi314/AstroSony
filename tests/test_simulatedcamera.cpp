#include "core/simulatedcamera.h"

#include <QSignalSpy>
#include <QtTest>

using namespace AstroSony;

class SimulatedCameraTest : public QObject {
    Q_OBJECT
private slots:
    void discoveryAndConnection();
    void validatesProperties();
    void captureIsAsynchronous();
    void cancellationAndDisconnectStopExposure();
    void rejectsInvalidCapture();
};

void SimulatedCameraTest::discoveryAndConnection()
{
    SimulatedCamera camera;
    QSignalSpy discovery(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy connections(&camera, &CameraBackend::connectionChanged);
    QSignalSpy properties(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);

    camera.discover();
    QCOMPARE(discovery.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(discovery.takeFirst().at(0));
    QCOMPARE(cameras.size(), 1);
    QVERIFY(cameras.first().simulated);
    QVERIFY(cameras.first().name.contains(QStringLiteral("simulated"), Qt::CaseInsensitive));
    camera.connectCamera(QStringLiteral("unknown"));
    QCOMPARE(errors.size(), 1);
    QCOMPARE(connections.size(), 0);
    camera.connectCamera(cameras.first().id);
    QCOMPARE(connections.size(), 1);
    QCOMPARE(connections.first().at(0).toBool(), true);
    QCOMPARE(properties.size(), 1);
    QVERIFY(!qvariant_cast<QList<CameraProperty>>(properties.first().at(0)).isEmpty());
    camera.disconnectCamera();
    QCOMPARE(connections.size(), 2);
    QCOMPARE(connections.last().at(0).toBool(), false);
}

void SimulatedCameraTest::validatesProperties()
{
    SimulatedCamera camera;
    QSignalSpy properties(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
    QCOMPARE(errors.size(), 1);
    camera.connectCamera(QStringLiteral("simulator:astrosony"));
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
    const auto values = qvariant_cast<QList<CameraProperty>>(properties.last().at(0));
    QCOMPARE(values.first().value, QStringLiteral("1600"));
    const auto count = properties.size();
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("invalid"));
    camera.setProperty(QStringLiteral("battery"), QStringLiteral("0%"));
    camera.setProperty(QStringLiteral("unknown"), QStringLiteral("anything"));
    QCOMPARE(properties.size(), count);
    QCOMPARE(errors.size(), 4);
}

void SimulatedCameraTest::captureIsAsynchronous()
{
    SimulatedCamera camera;
    camera.connectCamera(QStringLiteral("simulator:astrosony"));
    QSignalSpy started(&camera, &CameraBackend::captureStarted);
    QSignalSpy finished(&camera, &CameraBackend::captureFinished);
    camera.capture(20);
    QCOMPARE(started.size(), 1);
    QCOMPARE(finished.size(), 0);
    QTRY_COMPARE_WITH_TIMEOUT(finished.size(), 1, 1000);
    const QByteArray image = finished.first().at(0).toByteArray();
    QVERIFY(image.startsWith("P5\n320 240\n255\n"));
    QCOMPARE(image.size(), QByteArray("P5\n320 240\n255\n").size() + 320 * 240);
}

void SimulatedCameraTest::cancellationAndDisconnectStopExposure()
{
    SimulatedCamera camera;
    camera.connectCamera(QStringLiteral("simulator:astrosony"));
    QSignalSpy cancelled(&camera, &CameraBackend::captureCancelled);
    QSignalSpy finished(&camera, &CameraBackend::captureFinished);
    camera.capture(60);
    camera.cancelCapture();
    QCOMPARE(cancelled.size(), 1);
    QTest::qWait(100);
    QCOMPARE(finished.size(), 0);
    camera.capture(60);
    camera.disconnectCamera();
    QCOMPARE(cancelled.size(), 2);
    QTest::qWait(100);
    QCOMPARE(finished.size(), 0);
}

void SimulatedCameraTest::rejectsInvalidCapture()
{
    SimulatedCamera camera;
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy started(&camera, &CameraBackend::captureStarted);
    camera.capture(1);
    camera.connectCamera(QStringLiteral("simulator:astrosony"));
    camera.capture(0);
    camera.capture(24 * 60 * 60 * 1000 + 1);
    camera.capture(100);
    camera.capture(100);
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("100"));
    QCOMPARE(started.size(), 1);
    QCOMPARE(errors.size(), 5);
    camera.cancelCapture();
}

QTEST_GUILESS_MAIN(SimulatedCameraTest)
#include "test_simulatedcamera.moc"
