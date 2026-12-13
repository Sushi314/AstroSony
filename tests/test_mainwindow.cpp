#include "app/mainwindow.h"
#include "app/togglegeometry.h"
#include "core/camerabackend.h"
#include "app/style.h"

#include <QApplication>
#include <QAbstractItemView>
#include <QComboBox>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalSpy>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStandardPaths>
#include <QWheelEvent>
#include <QtTest>

class MainWindowTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase();
    void simulatedCameraWorkflow();
    void responsiveSidebar();
    void focusedControlsForwardWheel();
    void toggleGeometryAndScaling();
};

void MainWindowTest::toggleGeometryAndScaling()
{
    MainWindow window(nullptr, false);
    window.show();
    auto *toggle = window.findChild<QPushButton *>(QStringLiteral("crosshairButton"));
    QVERIFY(toggle);
    for (const bool checked : {false, true}) {
        toggle->setChecked(checked);
        const auto geometry = AstroSony::toggleGeometry(toggle->size(), checked);
        QCOMPARE(geometry.thumb.size(), QSizeF(12, 12));
        QCOMPARE(geometry.track.height(), qreal(16));
        QCOMPARE(geometry.thumb.center().y(), geometry.track.center().y());
        QCOMPARE(checked ? geometry.track.right() - geometry.thumb.right()
                         : geometry.thumb.left() - geometry.track.left(), qreal(2));
        for (const qreal scale : {1.0, 1.5, 2.0}) {
            QImage rendered((QSizeF(toggle->size()) * scale).toSize(), QImage::Format_ARGB32_Premultiplied);
            rendered.fill(Qt::transparent);
            QPainter painter(&rendered);
            painter.scale(scale, scale);
            toggle->render(&painter);
            painter.end();
            const QColor thumb = rendered.pixelColor((geometry.thumb.center() * scale).toPoint());
            QVERIFY2(thumb.red() > 180 && thumb.green() > 180 && thumb.blue() > 180,
                     "The antialiased thumb must remain centered and visible at each display scale");
        }
    }
}

static void wheelOver(QWidget *target, int delta)
{
    const QPoint local = target->rect().center();
    QWheelEvent event(QPointF(local), QPointF(target->mapToGlobal(local)), QPoint(), QPoint(0, delta),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(target, &event);
}

void MainWindowTest::focusedControlsForwardWheel()
{
    MainWindow window(nullptr, false);
    window.resize(700, 400);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *backend = window.findChild<AstroSony::CameraBackend *>();
    auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("sidebarScroll"));
    auto *duration = window.findChild<QSpinBox *>(QStringLiteral("durationSpinBox"));
    QVERIFY(connection && backend && scroll && duration);
    QTest::mouseClick(connection, Qt::LeftButton);
    auto *iso = window.findChild<QComboBox *>(QStringLiteral("property_iso"));
    QVERIFY(iso && iso->isEnabled() && duration->isEnabled());
    QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    QSignalSpy propertyChanges(backend, &AstroSony::CameraBackend::propertiesChanged);
    QSignalSpy numericChanges(duration, &QSpinBox::valueChanged);
    const auto testControl = [&](QWidget *focusWidget, QWidget *wheelTarget) {
        scroll->ensureWidgetVisible(focusWidget);
        focusWidget->setFocus();
        QCoreApplication::processEvents();
        auto *bar = scroll->verticalScrollBar();
        const int before = bar->value();
        const int delta = before < bar->maximum() ? -120 : 120;
        wheelOver(wheelTarget, delta);
        QCoreApplication::processEvents();
        QVERIFY2(bar->value() != before, "Wheel over a setting must scroll the sidebar");
    };
    const QString beforeIso = iso->currentText();
    testControl(iso, iso);
    QCOMPARE(iso->currentText(), beforeIso);
    QCOMPARE(propertyChanges.size(), 0);
    const int beforeDuration = duration->value();
    testControl(duration, duration);
    auto *editor = duration->findChild<QLineEdit *>();
    QVERIFY(editor);
    testControl(duration, editor);
    QCOMPARE(duration->value(), beforeDuration);
    QCOMPARE(numericChanges.size(), 0);
    QCOMPARE(propertyChanges.size(), 0);

    // Blocking wheel input must not block deliberate keyboard changes.
    scroll->ensureWidgetVisible(iso);
    iso->setFocus();
    QTest::keyClick(iso, Qt::Key_Down);
    QCOMPARE(iso->currentText(), QStringLiteral("1600"));
    QCOMPARE(propertyChanges.size(), 1);
    duration->setFocus();
    QTest::keyClick(duration, Qt::Key_Up);
    QCOMPARE(duration->value(), beforeDuration + 1);
    QCOMPARE(numericChanges.size(), 1);

    // An intentionally opened list retains normal wheel scrolling.
    for (int i = 0; i < 80; ++i) iso->addItem(QStringLiteral("test choice %1").arg(i));
    iso->showPopup();
    auto *view = iso->view();
    QVERIFY(view);
    QTRY_VERIFY(view->isVisible());
    QTRY_VERIFY(view->verticalScrollBar()->maximum() > 0);
    view->verticalScrollBar()->setValue(0);
    wheelOver(view->viewport(), -120);
    QTRY_VERIFY(view->verticalScrollBar()->value() > 0);
    iso->hidePopup();
    window.close();
}

void MainWindowTest::initTestCase()
{
    // Do not touch the user's normal window geometry or diagnostic log.
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("MainWindowTest"));
    qApp->setStyleSheet(QString::fromUtf8(applicationStyle));
}

void MainWindowTest::responsiveSidebar()
{
    MainWindow window(nullptr, false);
    window.show();
    auto *backend = window.findChild<AstroSony::CameraBackend *>();
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("sidebarScroll"));
    auto *scale = window.findChild<QComboBox *>(QStringLiteral("imageScale"));
    QVERIFY(backend); QVERIFY(connection); QVERIFY(scroll); QVERIFY(scale);
    connection->click();
    const QString veryLongValue = QStringLiteral("An exceptionally long camera supported setting value");
    emit backend->propertiesChanged({{QStringLiteral("long"), QStringLiteral("Exposure mode"), veryLongValue,
                                      {veryLongValue, QStringLiteral("Another long camera value")}, true}});
    auto *control = window.findChild<QComboBox *>(QStringLiteral("property_long"));
    QVERIFY(control);
    QCOMPARE(scale->currentText(), QStringLiteral("100%"));
    for (const QSize size : {QSize(640, 360), QSize(683, 384), QSize(700, 400), QSize(1024, 768), QSize(1366, 768), QSize(1920, 1080)}) {
        window.resize(size);
        QTest::qWait(80);
        if (size.width() <= 700)
            QVERIFY(qAbs(window.width() - size.width()) <= 1 && qAbs(window.height() - size.height()) <= 1);
        QVERIFY2(scroll->widget()->width() <= scroll->viewport()->width(), "Sidebar is wider than its viewport");
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        const QPoint position = control->mapTo(scroll->widget(), QPoint(0, 0));
        QVERIFY(position.x() >= 0);
        QVERIFY(position.x() + control->width() <= scroll->widget()->width());
    }
    window.close();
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
