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
extern "C" __declspec(dllimport) void FakePropertyMagnification(int);
extern "C" __declspec(dllimport) unsigned long long FakePropertyMagnificationRequest();
extern "C" __declspec(dllimport) void FakeA7IVModel(bool);
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeMediaUp();
extern "C" __declspec(dllimport) int FakeCalls();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnected();

using namespace AstroSony;

class SonyPropertiesTest : public QObject {
    Q_OBJECT
private slots:
    void confirmedAndUnconfirmedWrites();
    void bulbTimerGateAndLiveView();
    void a7ivWithoutInternalTimer();
    void cameraFocusMagnification();
};

static CameraProperty findProperty(const QSignalSpy &spy, const QString &id)
{
    if (!spy.isEmpty()) {
        const auto properties = qvariant_cast<QList<CameraProperty>>(spy.last().at(0));
        for (const auto &item : properties) if (item.id == id) return item;
    }
    return {};
}

void SonyPropertiesTest::cameraFocusMagnification()
{
    FakeReset();
    FakePropertyReset();
    SonyCamera camera;
    QSignalSpy discovered(&camera, &CameraBackend::camerasDiscovered);
    QSignalSpy settings(&camera, &CameraBackend::propertiesChanged);
    QSignalSpy errors(&camera, &CameraBackend::errorOccurred);
    camera.discover();
    QTRY_COMPARE(discovered.size(), 1);
    const auto cameras = qvariant_cast<QList<CameraInfo>>(discovered.first().at(0));
    camera.connectCamera(cameras.first().id);
    QTRY_VERIFY(FakeCalls() & 4);
    FakeConnected();
    QTRY_VERIFY(!settings.isEmpty());
    QVERIFY(findProperty(settings, QStringLiteral("focusMagnification")).id.isEmpty());

    FakePropertyMagnification(0);
    int updates = settings.size();
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
    QTRY_VERIFY(settings.size() > updates);
    auto property = findProperty(settings, QStringLiteral("focusMagnification"));
    QCOMPARE(property.value, QStringLiteral("Off"));
    QVERIFY(!property.writable);
    camera.setProperty(QStringLiteral("focusMagnification"), QStringLiteral("4.0×"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 0);
    errors.clear();

    FakePropertyMagnification(1);
    updates = settings.size();
    camera.setProperty(QStringLiteral("iso"), QStringLiteral("800"));
    QTRY_VERIFY(settings.size() > updates);
    property = findProperty(settings, QStringLiteral("focusMagnification"));
    QVERIFY(property.writable);
    QVERIFY(property.choices.contains(QStringLiteral("4.0×")));
    camera.setProperty(QStringLiteral("focusMagnification"), QStringLiteral("8.0×"));
    QTRY_VERIFY(!errors.isEmpty());
    QCOMPARE(FakePropertyWrites(), 0);
    errors.clear();

    camera.setProperty(QStringLiteral("focusMagnification"), QStringLiteral("4.0×"));
    QTRY_COMPARE(FakePropertyWrites(), 1);
    QTRY_COMPARE(findProperty(settings, QStringLiteral("focusMagnification")).value, QStringLiteral("4.0×"));
    QCOMPARE(FakePropertyMagnificationRequest(), 0x00000028ffffffffULL);
    QVERIFY(errors.isEmpty()); // Position differs on readback; ratio still confirms.

    FakePropertyAccept(false);
    camera.setProperty(QStringLiteral("focusMagnification"), QStringLiteral("Off"));
    QTRY_COMPARE(FakePropertyWrites(), 2);
    QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
    QCOMPARE(findProperty(settings, QStringLiteral("focusMagnification")).value, QStringLiteral("4.0×"));
    QVERIFY(errors.last().at(0).toString().contains(QStringLiteral("did not confirm")));

    camera.disconnectCamera();
    QTRY_VERIFY(FakeCalls() & 8);
    FakeDisconnected();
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
