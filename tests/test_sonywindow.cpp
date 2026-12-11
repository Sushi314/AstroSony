#include "app/mainwindow.h"
#include "core/simulatedcamera.h"

#include <QApplication>
#include <QComboBox>
#include <QPushButton>
#include <QStandardPaths>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnectedCode(unsigned int);
extern "C" __declspec(dllimport) void FakeSetCameraPresent(bool);
extern "C" __declspec(dllimport) int FakeConnectCount();

class SonyWindowTest : public QObject {
    Q_OBJECT
private slots:
    void cancelReconnection();
    void confirmedValueOutsideChoices();
};

void SonyWindowTest::cancelReconnection()
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("SonyWindowTest"));
    FakeReset();
    MainWindow window;
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    QVERIFY(cameras);
    QVERIFY(connection);
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));
    FakeSetCameraPresent(false);
    FakeDisconnectedCode(0x8207);
    QTRY_COMPARE(connection->text(), QStringLiteral("Cancel reconnect"));
    QVERIFY(connection->isEnabled());
    QVERIFY(!cameras->isEnabled());
    connection->click();
    QTRY_COMPARE(connection->text(), QStringLiteral("Connect"));
    QTRY_VERIFY(cameras->isEnabled());
    QCOMPARE(FakeConnectCount(), 1);
    window.close();
    QTRY_VERIFY(!window.isVisible());
}

void SonyWindowTest::confirmedValueOutsideChoices()
{
    // Deliver controlled backend snapshots without a physical camera. The
    // current readback is allowed to be outside the camera's writable list.
    MainWindow window(nullptr, false);
    window.show();
    auto *backend = window.findChild<AstroSony::SimulatedCamera *>();
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    QVERIFY(backend);
    QVERIFY(connection);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));

    const auto snapshot = [](const QString &current) {
        return QList<AstroSony::CameraProperty>{{QStringLiteral("shutter"), QStringLiteral("Shutter"),
            current, {QStringLiteral("1/125"), QStringLiteral("1/60")}, true}};
    };
    QSignalSpy updates(backend, &AstroSony::CameraBackend::propertiesChanged);
    emit backend->propertiesChanged(snapshot(QStringLiteral("1/4")));
    auto *control = window.findChild<QComboBox *>(QStringLiteral("property_shutter"));
    QVERIFY(control);
    QCOMPARE(control->currentText(), QStringLiteral("1/4"));
    QVERIFY(!control->isEnabled());
    QCOMPARE(updates.size(), 1);

    // Exercise the existing-widget update path and verify that signal
    // suppression prevents either refresh from writing a camera setting.
    emit backend->propertiesChanged(snapshot(QStringLiteral("1/60")));
    QCOMPARE(control->currentText(), QStringLiteral("1/60"));
    QVERIFY(control->isEnabled());
    emit backend->propertiesChanged(snapshot(QStringLiteral("1/2")));
    QCOMPARE(control->currentText(), QStringLiteral("1/2"));
    QVERIFY(!control->isEnabled());
    QCOMPARE(updates.size(), 3);
    window.close();
}

QTEST_MAIN(SonyWindowTest)
#include "test_sonywindow.moc"
