#include "core/sonycamera.h"

#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakePropertyReset();
extern "C" __declspec(dllimport) void FakePropertyAccept(bool);
extern "C" __declspec(dllimport) void FakePropertyWritable(bool);
extern "C" __declspec(dllimport) int FakePropertyWrites();
extern "C" __declspec(dllimport) void FakePropertyGetError(bool);
extern "C" __declspec(dllimport) void FakePropertyShutter(unsigned int);
extern "C" __declspec(dllimport) void FakePropertyFileType(unsigned int);
extern "C" __declspec(dllimport) void FakePropertyBulbTimer(int);
extern "C" __declspec(dllimport) void FakePropertyBulbPrerequisites(int, int, int, int);
extern "C" __declspec(dllimport) void FakePropertyBulbModes(int, int);
extern "C" __declspec(dllimport) void FakeA7IVModel(bool);
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeMediaUp();
extern "C" __declspec(dllimport) int FakeCalls();
extern "C" __declspec(dllimport) int FakeConnectCount();
extern "C" __declspec(dllimport) int FakeDisconnectCount();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnected();
extern "C" __declspec(dllimport) void FakeStorage(int, int, int);
extern "C" __declspec(dllimport) void FakeLiveQuality(int, int, int);
extern "C" __declspec(dllimport) int FakeLiveQualityValue();
extern "C" __declspec(dllimport) void FakeCard(int, int, int);

using namespace AstroSony;

class SonyPropertiesTest : public QObject {
    Q_OBJECT
private slots:
    void confirmedAndUnconfirmedWrites();
    void bulbTimerGateAndLiveView();
    void a7ivWithoutInternalTimer();
    void storageChoicesAndReadback();
    void liveQualityCapabilities();
    void selectedCardProblems();
    void nativeCameraOnlyDestinationCaptureExactlyOnce();
};

static CameraProperty findProperty(const QSignalSpy &spy, const QString &id)
{
    if (!spy.isEmpty()) {
        const auto properties = qvariant_cast<QList<CameraProperty>>(spy.last().at(0));
        for (const auto &item : properties) if (item.id == id) return item;
    }
    return {};
}

void SonyPropertiesTest::storageChoicesAndReadback()
{
    FakeReset(); FakePropertyReset();
    FakeStorage(1, 1, 7); // All three SDK destinations writable.
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    camera.discover(); QTRY_COMPARE(found.size(), 1);
    const QString cameraId = qvariant_cast<QList<CameraInfo>>(found.first().at(0)).first().id;
    camera.connectCamera(cameraId);
    QTRY_VERIFY(FakeCalls() & 4); FakeConnected(); QTRY_VERIFY(!settings.isEmpty());
    auto destination = findProperty(settings, QStringLiteral("storageDestination"));
    QCOMPARE(destination.value, QStringLiteral("Computer only"));
    QCOMPARE(destination.choices, (QStringList{QStringLiteral("Computer only"), QStringLiteral("Camera only"), QStringLiteral("Computer + Camera")}));
    QVERIFY(destination.writable);
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Camera only"));
    QTRY_COMPARE(FakePropertyWrites(), 1);
    QTRY_COMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Camera only"));
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Computer + Camera"));
    QTRY_COMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Computer + Camera"));
    QCOMPARE(FakePropertyWrites(), 1); // SDK already uses both destinations.
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Unsupported"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 1);
    errors.clear();
    FakeStorage(3, 1, 5); // Only dual recording is required for virtual Camera only.
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Camera only"));
    QTRY_COMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Camera only"));
    QCOMPARE(FakePropertyWrites(), 1);
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Computer + Camera"));
    QTRY_COMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Computer + Camera"));
    errors.clear();
    FakeStorage(3, 0, 7); // Camera reports a read-only destination.
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Computer only"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 1);
    errors.clear();
    // A successful SDK write is not a confirmed camera setting when readback
    // remains unchanged. This also protects destination persistence.
    FakeStorage(3, 1, 7);
    FakePropertyAccept(false);
    camera.setProperty(QStringLiteral("storageDestination"), QStringLiteral("Computer only"));
    QTRY_COMPARE(FakePropertyWrites(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("did not confirm")));
    QCOMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Computer + Camera"));
    camera.disconnectCamera(); QTRY_VERIFY(FakeCalls() & 8); FakeDisconnected();
    QTRY_VERIFY(state.size() >= 2);
    const int previousUpdates = settings.size();
    camera.connectCamera(cameraId);
    QTRY_COMPARE(FakeConnectCount(), 2);
    FakeConnected();
    QTRY_VERIFY(settings.size() > previousUpdates);
    QCOMPARE(findProperty(settings, QStringLiteral("storageDestination")).value, QStringLiteral("Computer + Camera"));
    // Reconnection reads the camera setting and does not silently override it.
    QCOMPARE(FakePropertyWrites(), 2);
    camera.disconnectCamera(); QTRY_COMPARE(FakeDisconnectCount(), 2); FakeDisconnected();
    QTRY_VERIFY(state.size() >= 4);
}

void SonyPropertiesTest::nativeCameraOnlyDestinationCaptureExactlyOnce()
{
    for (bool delayed : {false, true}) {
        FakeReset(); FakePropertyReset(); FakeStorage(2, 1, 7); FakePropertyFileType(1);
        SonyCamera camera;
        QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
        QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
        camera.discover(); QTRY_COMPARE(found.size(), 1);
        camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.first().at(0)).first().id);
        QTRY_VERIFY(FakeCalls() & 4); FakeConnected(); QTRY_VERIFY(!settings.isEmpty());
        if (delayed) FakePropertyAccept(false);
        camera.captureToDirectory({});
        QTRY_COMPARE(FakePropertyWrites(), 1);
        if (delayed) {
            QTest::qWait(150);
            QCOMPARE(FakeMediaDown(), 0);
            FakeStorage(3, 1, 7); // Simulate later camera readback.
        }
        QTRY_COMPARE_WITH_TIMEOUT(FakeMediaDown(), 1, 2500);
        QTest::qWait(600);
        QCOMPARE(FakeMediaDown(), 1);
        camera.cancelCapture();
        QTRY_VERIFY(FakeCalls() & 8);
        FakeDisconnected();
    }
}

void SonyPropertiesTest::liveQualityCapabilities()
{
    FakeReset(); FakePropertyReset();
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    camera.discover(); QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.first().at(0)).first().id);
    QTRY_VERIFY(FakeCalls() & 4); FakeConnected(); QTRY_VERIFY(!settings.isEmpty());
    QVERIFY(findProperty(settings, QStringLiteral("liveViewQuality")).id.isEmpty());
    const auto refresh = [&] {
        const int count = settings.size();
        camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
        QTRY_VERIFY(settings.size() > count);
    };
    FakeLiveQuality(0, 0, 3); refresh();
    QVERIFY(findProperty(settings, QStringLiteral("liveViewQuality")).id.isEmpty());
    FakeLiveQuality(0, 1, 1); refresh();
    QVERIFY(findProperty(settings, QStringLiteral("liveViewQuality")).id.isEmpty());
    const int initialWrites = FakePropertyWrites();
    // Start while the quality property is unavailable; no selector is exposed.
    FakeLiveQuality(-1, 0, 0); refresh();
    camera.startLiveView();
    QTest::qWait(100);
    QCOMPARE(FakePropertyWrites(), initialWrites);
    // A later property refresh retries and applies the highest supported value.
    FakeLiveQuality(0, 1, 3); refresh();
    QTRY_COMPARE(FakePropertyWrites(), initialWrites + 1);
    QTRY_COMPARE(FakeLiveQualityValue(), 1);
    QVERIFY(findProperty(settings, QStringLiteral("liveViewQuality")).id.isEmpty());
    camera.stopLiveView();
    FakeLiveQuality(0, 1, 3);
    camera.startLiveView();
    QTRY_COMPARE_WITH_TIMEOUT(FakePropertyWrites(), initialWrites + 2, 7000);
    QCOMPARE(FakeLiveQualityValue(), 1);
    camera.stopLiveView();
    camera.disconnectCamera(); QTRY_VERIFY(FakeCalls() & 8); FakeDisconnected();
}

void SonyPropertiesTest::selectedCardProblems()
{
    FakeReset(); FakePropertyReset(); FakeStorage(2, 1, 7);
    FakeCard(1, 1, 0); // Slot 1, no card.
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    camera.discover(); QTRY_COMPARE(found.size(), 1);
    camera.connectCamera(qvariant_cast<QList<CameraInfo>>(found.first().at(0)).first().id);
    QTRY_VERIFY(FakeCalls() & 4); FakeConnected(); QTRY_VERIFY(!settings.isEmpty());
    camera.captureToDirectory(directory.path());
    QTRY_VERIFY(!errors.isEmpty());
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("slot 1")));
    QCOMPARE(FakeMediaDown(), 0);
    errors.clear();
    FakeCard(2, 0, 0); // Slot 2, readable card but full.
    camera.captureToDirectory(directory.path());
    QTRY_VERIFY(!errors.isEmpty());
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("slot 2")));
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("remaining shots")));
    QCOMPARE(FakeMediaDown(), 0);
    camera.disconnectCamera(); QTRY_VERIFY(FakeCalls() & 8); FakeDisconnected();
}

void SonyPropertiesTest::confirmedAndUnconfirmedWrites()
{
    FakeReset();
    FakePropertyReset();
    SonyCamera camera;
    QSignalSpy discovered(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    camera.discover();
    QTRY_COMPARE(discovered.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(discovered.first().at(0));
    QCOMPARE(cameras.size(), 1);
    camera.connectCamera(cameras.first().id);
    QTRY_VERIFY(FakeCalls() & 4);
    FakeConnected();
    QTRY_VERIFY(!settings.isEmpty());
    QCOMPARE(findProperty(settings, QStringLiteral("iso")).value, QStringLiteral("800"));
    QCOMPARE(findProperty(settings, QStringLiteral("battery")).value, QStringLiteral("75%"));
    QCOMPARE(findProperty(settings, QStringLiteral("shutter")).value, QStringLiteral("1/125"));
    QVERIFY(findProperty(settings, QStringLiteral("iso")).choices.contains(QStringLiteral("1600")));
    QVERIFY(!findProperty(settings, QStringLiteral("battery")).writable);

    camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
    QTRY_COMPARE(FakePropertyWrites(), 1);
    QTRY_COMPARE(findProperty(settings, QStringLiteral("iso")).value, QStringLiteral("1600"));
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("3200"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 1);
    errors.clear();

    FakePropertyWritable(false);
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 1);
    errors.clear();
    FakePropertyWritable(true);
    FakePropertyAccept(false);
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
    QTRY_COMPARE(FakePropertyWrites(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
    QCOMPARE(findProperty(settings, QStringLiteral("iso")).value, QStringLiteral("1600"));
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("did not confirm")));

    // A failed SDK read must remove previous values rather than leaving stale
    // settings or allowing capture against outdated safety information.
    errors.clear();
    FakePropertyGetError(true);
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
    QTRY_VERIFY(findProperty(settings, QStringLiteral("iso")).id.isEmpty());
    QVERIFY(!errors.isEmpty());
    FakePropertyGetError(false);

    // Malformed shutter values are not valid capture settings.
    FakePropertyAccept(true);
    for (unsigned int invalid : {0x00010000u, 0x0000007du}) {
        FakePropertyShutter(invalid);
        const int previousUpdates = settings.size();
        camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
        QTRY_VERIFY(settings.size() > previousUpdates);
        errors.clear();
        camera.captureToDirectory(QStringLiteral("."));
        QTRY_VERIFY(!errors.isEmpty());
        QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("shutter")));
        QCOMPARE(FakeMediaDown(), 0);
    }
    FakePropertyShutter((1u << 16) | 125u);
    for (unsigned int unsupported : {3u, 5u}) { // RAW+JPEG without PC-save metadata, HEIF
        FakePropertyFileType(unsupported);
        const int previousUpdates = settings.size();
        camera.setProperty(QStringLiteral("iso"), QStringLiteral("1600"));
        QTRY_VERIFY(settings.size() > previousUpdates);
        errors.clear();
        camera.captureToDirectory(QStringLiteral("."));
        QTRY_VERIFY(!errors.isEmpty());
        QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("transfer format")));
        QCOMPARE(FakeMediaDown(), 0);
    }

    camera.disconnectCamera();
    QTRY_VERIFY(FakeCalls() & 8);
    FakeDisconnected();
    QTRY_VERIFY(state.size() >= 2);
}

void SonyPropertiesTest::bulbTimerGateAndLiveView()
{
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QCoreApplication::setApplicationName(QStringLiteral("SonyPropertyBulbTest"));
    QTemporaryDir destination;
    QVERIFY(destination.isValid());
    FakeReset();
    FakePropertyReset();
    FakePropertyShutter(0); // BULB
    FakePropertyFileType(1); // JPEG, with host transfer available in the fake.
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy state(&camera, &CameraBackend::connectionChanged);
    camera.discover();
    QTRY_COMPARE(found.size(), 1);
    const auto devices = qvariant_cast<QList<CameraInfo>>(found.first().at(0));
    QCOMPARE(devices.size(), 1);
    camera.connectCamera(devices.first().id);
    QTRY_VERIFY(FakeCalls() & 4);
    FakeConnected();
    QTRY_VERIFY(!settings.isEmpty());
    QCOMPARE(findProperty(settings, QStringLiteral("shutter")).value, QStringLiteral("BULB"));

    // Missing or enabled camera timer is not equivalent to confirmed Off.
    for (int timer : {-1, -2, 1, 2}) {
        FakePropertyBulbTimer(timer);
        const int previousUpdates = settings.size();
        camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
        QTRY_VERIFY(settings.size() > previousUpdates);
        errors.clear();
        camera.captureToDirectory(destination.path(), 10);
        QTRY_VERIFY(!errors.isEmpty());
        QVERIFY(errors.last().at(0).toString().contains(timer == 1 ? QStringLiteral("enabled") : QStringLiteral("unavailable")));
        QCOMPARE(FakeMediaDown(), 0);
    }

    FakePropertyBulbTimer(0);
    const int previousUpdates = settings.size();
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
    QTRY_VERIFY(settings.size() > previousUpdates);
    for (int invalid : {0, 86401}) {
        errors.clear();
        camera.captureToDirectory(destination.path(), invalid);
        QTRY_VERIFY(!errors.isEmpty());
        QCOMPARE(FakeMediaDown(), 0);
    }

    errors.clear();
    camera.captureToDirectory(destination.path(), 10);
    QTRY_COMPARE(FakeMediaDown(), 1);
    camera.startLiveView();
    QTRY_VERIFY(!errors.isEmpty());
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("Live view cannot be started")));
    camera.cancelCapture();
    QTRY_COMPARE(FakeMediaUp(), 1);
    camera.disconnectCamera();
    QTRY_VERIFY(FakeCalls() & 8);
    FakeDisconnected();
    QTRY_VERIFY(state.size() >= 2);
}

void SonyPropertiesTest::a7ivWithoutInternalTimer()
{
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir destination;
    QVERIFY(destination.isValid());
    FakeReset(); FakePropertyReset(); FakeA7IVModel(true);
    FakePropertyShutter(0); FakePropertyFileType(1);
    FakePropertyBulbPrerequisites(1, 2, 1, 1); // Manual, mechanical, single, NR off.
    FakePropertyBulbModes(1, 1); // Silent off, camera interval off.
    SonyCamera camera;
    QSignalSpy found(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    QSignalSpy diagnostics(&camera, &SonyCamera::diagnosticMessage);
    camera.discover(); QTRY_COMPARE(found.size(), 1);
    const auto devices = qvariant_cast<QList<CameraInfo>>(found.first().at(0));
    camera.connectCamera(devices.first().id);
    QTRY_VERIFY(FakeCalls() & 4); FakeConnected();
    QTRY_VERIFY(!settings.isEmpty());
    auto refresh = [&] {
        const int oldSize = settings.size();
        camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
        QTRY_VERIFY(settings.size() > oldSize);
        errors.clear();
    };
    auto rejected = [&](const QString &reason) {
        camera.captureToDirectory(destination.path(), 10);
        QTRY_VERIFY(!errors.isEmpty());
        QVERIFY2(errors.last().at(0).toString().contains(reason), qPrintable(errors.last().at(0).toString()));
        QCOMPARE(FakeMediaDown(), 0);
    };
    // A failed fresh read must invalidate the previously known shutter and
    // timer state, with no shutter command sent.
    FakePropertyGetError(true);
    camera.captureToDirectory(destination.path(), 10);
    QTRY_VERIFY(errors.size() >= 2);
    QVERIFY(errors.first().at(0).toString().contains(QStringLiteral("could not be read")));
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("confirmed shutter")));
    QCOMPARE(FakeMediaDown(), 0);
    FakePropertyGetError(false); errors.clear();
    // A setting changed on the camera without a callback must be read again
    // before the SDK receives a shutter command.
    FakePropertyBulbPrerequisites(2, 2, 1, 1);
    rejected(QStringLiteral("Manual"));
    FakePropertyBulbPrerequisites(1, 2, 1, 1);
    // A property reported but unreadable is not equivalent to table-proven absence.
    FakePropertyBulbTimer(-2); refresh(); rejected(QStringLiteral("unavailable"));
    FakePropertyBulbTimer(1); refresh(); rejected(QStringLiteral("enabled"));
    FakePropertyBulbTimer(-1);
    FakePropertyBulbPrerequisites(2, 2, 1, 1); refresh(); rejected(QStringLiteral("Manual"));
    FakePropertyBulbPrerequisites(1, 3, 1, 1); refresh(); rejected(QStringLiteral("Mechanical"));
    FakePropertyBulbPrerequisites(1, 2, 0x10001, 1); refresh(); rejected(QStringLiteral("Single Shooting"));
    FakePropertyBulbPrerequisites(1, 2, 1, 2); FakePropertyBulbModes(2, 1); refresh(); rejected(QStringLiteral("Silent Mode"));
    FakePropertyBulbModes(1, 2); refresh(); rejected(QStringLiteral("interval shooting"));
    FakePropertyBulbModes(1, 1); refresh();
    camera.captureToDirectory(destination.path(), 0);
    QTRY_VERIFY(!errors.isEmpty());
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("duration")));
    errors.clear();
    camera.captureToDirectory(destination.path(), 10);
    QTRY_COMPARE(FakeMediaDown(), 1);
    camera.cancelCapture(); QTRY_COMPARE(FakeMediaUp(), 1);
    bool reportedUnsupported = false;
    for (const auto &entry : diagnostics) if (entry.at(0).toString().contains(QStringLiteral("unsupported"))) reportedUnsupported = true;
    QVERIFY(reportedUnsupported);
    camera.disconnectCamera(); QTRY_VERIFY(FakeCalls() & 8); FakeDisconnected();
}

QTEST_GUILESS_MAIN(SonyPropertiesTest)
#include "test_sonyproperties.moc"
