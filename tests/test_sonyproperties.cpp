#include "core/sonycamera.h"

#include <QSignalSpy>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakePropertyReset();
extern "C" __declspec(dllimport) void FakePropertyAccept(bool);
extern "C" __declspec(dllimport) void FakePropertyWritable(bool);
extern "C" __declspec(dllimport) int FakePropertyWrites();
extern "C" __declspec(dllimport) void FakePropertyGetError(bool);
extern "C" __declspec(dllimport) void FakePropertyShutter(unsigned int);
extern "C" __declspec(dllimport) void FakePropertyFileType(unsigned int);
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeCalls();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnected();

using namespace AstroSony;

class SonyPropertiesTest : public QObject {
    Q_OBJECT
private slots:
    void confirmedAndUnconfirmedWrites();
};

static CameraProperty findProperty(const QSignalSpy &spy, const QString &id)
{
    if (!spy.isEmpty()) {
        const auto properties = qvariant_cast<QList<CameraProperty>>(spy.last().at(0));
        for (const auto &item : properties) if (item.id == id) return item;
    }
    return {};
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

QTEST_GUILESS_MAIN(SonyPropertiesTest)
#include "test_sonyproperties.moc"
