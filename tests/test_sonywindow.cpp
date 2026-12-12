#include "app/mainwindow.h"
#include "app/imageviewer.h"
#include "app/style.h"
#include "core/simulatedcamera.h"
#include "core/sonycamera.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QToolButton>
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
    const QString reviewDirectory = qEnvironmentVariable("ASTROSONY_UI_REVIEW_DIR");
    if (!reviewDirectory.isEmpty()) {
        QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
        qApp->setStyleSheet(QString::fromUtf8(applicationStyle));
    }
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
    if (!reviewDirectory.isEmpty()) {
        QVERIFY(QDir().mkpath(reviewDirectory));
        QComboBox *captureMode = nullptr;
        for (auto *combo : window.findChildren<QComboBox *>()) {
            if (combo->findText(QStringLiteral("Sequence")) >= 0) {
                captureMode = combo;
                break;
            }
        }
        QVERIFY(captureMode);
        captureMode->setCurrentText(QStringLiteral("Sequence"));
        const auto fixture = qEnvironmentVariable("ASTROSONY_RAW_TEST_FILE");
        if (!fixture.isEmpty()) {
            auto *sony = window.findChild<AstroSony::SonyCamera *>();
            auto *viewer = window.findChild<ImageViewer *>();
            QVERIFY(sony);
            QVERIFY(viewer);
            emit sony->fileTransferred(fixture);
            QTRY_VERIFY_WITH_TIMEOUT(!viewer->pixmap().isNull(), 10000);
        }
        for (auto *button : window.findChildren<QToolButton *>())
            if (button->text() == QStringLiteral("Histogram / Stretch")) button->setChecked(true);
        for (auto *button : window.findChildren<QPushButton *>())
            if (button->text().startsWith(QStringLiteral("Focusing"))) button->setChecked(true);
        window.resize(1920, 1080);
        QTest::qWait(100);
        QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("sony-fake-1920x1080.png"))));
        window.resize(1366, 768);
        QTest::qWait(100);
        QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("sony-fake-1366x768.png"))));
        if (!fixture.isEmpty() && AstroSony::RawImageLoader::available()) {
            QPushButton *fullRaw = nullptr;
            for (auto *button : window.findChildren<QPushButton *>())
                if (button->text() == QStringLiteral("Full RAW")) fullRaw = button;
            QVERIFY(fullRaw);
            QVERIFY(fullRaw->isEnabled());
            fullRaw->click();
            auto *viewer = window.findChild<ImageViewer *>();
            QTRY_VERIFY_WITH_TIMEOUT(viewer->pixmap().width() > 5000, 30000);
            QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("sony-fake-raw-1366x768.png"))));
        }
    }
    auto *sony = window.findChild<AstroSony::SonyCamera *>();
    auto *log = window.findChild<QPlainTextEdit *>();
    QCheckBox *verbose = nullptr;
    for (auto *checkbox : window.findChildren<QCheckBox *>())
        if (checkbox->text() == QStringLiteral("Verbose SDK diagnostics")) verbose = checkbox;
    QVERIFY(sony);
    QVERIFY(log);
    QVERIFY(verbose);
    const QString normalNotice = QStringLiteral("Sony OnPropertyChanged: CrError_None (test)");
    const QString errorNotice = QStringLiteral("Sony OnPropertyChanged: CrError_Unexpected (test)");
    emit sony->diagnosticMessage(normalNotice);
    emit sony->diagnosticMessage(errorNotice);
    QVERIFY(!log->toPlainText().contains(normalNotice));
    QVERIFY(log->toPlainText().contains(errorNotice));
    verbose->setChecked(true);
    emit sony->diagnosticMessage(normalNotice);
    QVERIFY(log->toPlainText().contains(normalNotice));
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
