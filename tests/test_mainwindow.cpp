#include "app/mainwindow.h"
#include "core/camerabackend.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QPixmap>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStandardPaths>
#include <QtTest>

class MainWindowTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void simulatedCameraWorkflow();
};

void MainWindowTest::initTestCase()
{
    // Do not touch the user's normal window geometry or diagnostic log.
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("MainWindowTest"));
}

void MainWindowTest::simulatedCameraWorkflow()
{
    MainWindow window(nullptr, false);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());

    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *capture = window.findChild<QPushButton *>(QStringLiteral("primary"));
    auto *cancel = window.findChild<QPushButton *>(QStringLiteral("cancelButton"));
    auto *duration = window.findChild<QSpinBox *>(QStringLiteral("durationSpinBox"));
    QLabel *viewer = nullptr;
    for (auto *candidate : window.findChildren<QLabel *>()) {
        if (candidate->property("testId").toString() == QStringLiteral("imageViewer")) {
            viewer = candidate;
            break;
        }
    }
    auto *progress = window.findChild<QProgressBar *>(QStringLiteral("captureProgress"));
    auto *backend = window.findChild<AstroSony::CameraBackend *>();
    QVERIFY(cameras);
    QVERIFY(connection);
    QVERIFY(capture);
    QVERIFY(cancel);
    QVERIFY(duration);
    QVERIFY(viewer);
    QVERIFY(progress);
    QVERIFY(backend);

    QCOMPARE(cameras->count(), 1);
    QVERIFY(cameras->currentText().contains(QStringLiteral("simulated"), Qt::CaseInsensitive));
    QVERIFY(connection->isEnabled());
    QVERIFY(!capture->isEnabled());
    QVERIFY(!cancel->isEnabled());

    QTest::mouseClick(connection, Qt::LeftButton);
    QVERIFY(!cameras->isEnabled());
    QVERIFY(capture->isEnabled());
    QVERIFY(duration->isEnabled());

    QPointer<QComboBox> iso = window.findChild<QComboBox *>(QStringLiteral("property_iso"));
    QVERIFY(iso);
    QCOMPARE(iso->currentText(), QStringLiteral("800"));
    QSignalSpy propertyChanges(backend, &AstroSony::CameraBackend::propertiesChanged);
    QVERIFY(propertyChanges.isValid());
    iso->setFocus();
    QTRY_VERIFY(iso->hasFocus());
    QTest::keyClick(iso, Qt::Key_Down);
    QCOMPARE(propertyChanges.size(), 1);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(iso);
    QCOMPARE(window.findChild<QComboBox *>(QStringLiteral("property_iso")), iso.data());
    QCOMPARE(iso->currentText(), QStringLiteral("1600"));
    QVERIFY(iso->hasFocus());

    duration->setValue(1);
    QTest::mouseClick(capture, Qt::LeftButton);
    QVERIFY(!capture->isEnabled());
    QVERIFY(!iso->isEnabled());
    QVERIFY(cancel->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(!viewer->pixmap().isNull(), 3000);
    QCOMPARE(progress->value(), progress->maximum());
    QVERIFY(capture->isEnabled());
    QVERIFY(!cancel->isEnabled());
    QVERIFY(iso->isEnabled());

    duration->setValue(10);
    QTest::mouseClick(capture, Qt::LeftButton);
    QVERIFY(cancel->isEnabled());
    QTest::mouseClick(cancel, Qt::LeftButton);
    QVERIFY(!cancel->isEnabled());
    QVERIFY(capture->isEnabled());
    QCOMPARE(progress->value(), progress->minimum());

    QTest::mouseClick(connection, Qt::LeftButton);
    QVERIFY(cameras->isEnabled());
    QVERIFY(!capture->isEnabled());
    QVERIFY(!duration->isEnabled());
    QVERIFY(!cancel->isEnabled());
    window.close();
}

QTEST_MAIN(MainWindowTest)
#include "test_mainwindow.moc"
