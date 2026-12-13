#include "app/mainwindow.h"
#include "app/imageviewer.h"
#include "app/style.h"
#include "core/simulatedcamera.h"
#include "core/sonycamera.h"

#include <QApplication>
#include <QAbstractItemView>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHelpEvent>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QWheelEvent>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeConnected();
extern "C" __declspec(dllimport) void FakeDisconnectedCode(unsigned int);
extern "C" __declspec(dllimport) void FakeSetCameraPresent(bool);
extern "C" __declspec(dllimport) int FakeConnectCount();
extern "C" __declspec(dllimport) void FakeMediaImage(const unsigned char *, int);
extern "C" __declspec(dllimport) int FakePropertyWrites();
extern "C" __declspec(dllimport) void FakePropertyReset();
extern "C" __declspec(dllimport) void FakeSwitchProperties(int, int);
extern "C" __declspec(dllimport) void FakePropertyAccept(bool);

class SonyWindowTest : public QObject {
    Q_OBJECT
private slots:
    void cancelReconnection();
    void confirmedValueOutsideChoices();
    void responsiveSidebar();
    void livePeakingOverlay();
    void liveViewConfirmationAndTimeout();
    void wheelDoesNotWriteCamera();
    void compactCameraSwitches();
    void frameTypeGuidance();
};

void SonyWindowTest::frameTypeGuidance()
{
    FakeReset();
    MainWindow window;
    window.resize(900, 700);
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    QVERIFY(cameras && connection);
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));
    auto *frames = window.findChild<QComboBox *>(QStringLiteral("frameType"));
    QVERIFY(frames);
    const QStringList expected{QStringLiteral("Light"), QStringLiteral("Dark"),
                               QStringLiteral("Flat"), QStringLiteral("Bias"),
                               QStringLiteral("Dark flat"), QStringLiteral("Test Image")};
    QCOMPARE(frames->count(), expected.size());
    for (int i = 0; i < frames->count(); ++i) {
        QCOMPARE(frames->itemText(i), expected.at(i));
        const QString tip = frames->itemData(i, Qt::ToolTipRole).toString();
        QVERIFY2(!tip.isEmpty(), qPrintable(expected.at(i)));
        frames->setCurrentIndex(i);
        QCOMPARE(frames->toolTip(), tip);
    }
    QCOMPARE(frames->itemData(frames->findText(QStringLiteral("Test Image"))).toInt(),
             int(AstroSony::CaptureFrameType::TestImage));
    frames->showPopup();
    auto *view = frames->view();
    QVERIFY(view);
    QTRY_VERIFY(view->isVisible());
    const int flat = frames->findText(QStringLiteral("Flat"));
    const QRect itemRect = view->visualRect(view->model()->index(flat, 0));
    QVERIFY(itemRect.isValid());
    const QPoint pos = itemRect.center();
    QHelpEvent help(QEvent::ToolTip, pos, view->viewport()->mapToGlobal(pos));
    QCoreApplication::sendEvent(view->viewport(), &help);
    QTRY_VERIFY(QToolTip::isVisible());
    QCOMPARE(QToolTip::text(), frames->itemData(flat, Qt::ToolTipRole).toString());
    QToolTip::hideText();
    frames->hidePopup();
    window.close();
    QTimer::singleShot(100, [] { FakeDisconnectedCode(0); });
    QTRY_VERIFY(!window.isVisible());
}

void SonyWindowTest::compactCameraSwitches()
{
    FakeReset();
    FakePropertyReset();
    // The camera starts in modes which are deliberately not offered by the
    // application. Connecting must not write or falsely select either mode.
    FakeSwitchProperties(2, 3);
    MainWindow window;
    window.resize(900, 600);
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));
    QWidget *focus = nullptr;
    QWidget *format = nullptr;
    QTRY_VERIFY((focus = window.findChild<QWidget *>(QStringLiteral("property_focus"))));
    QTRY_VERIFY((format = window.findChild<QWidget *>(QStringLiteral("property_fileType"))));
    auto *mf = focus->findChild<QPushButton *>(QStringLiteral("firstSegment"));
    auto *af = focus->findChild<QPushButton *>(QStringLiteral("secondSegment"));
    auto *raw = format->findChild<QPushButton *>(QStringLiteral("firstSegment"));
    auto *jpg = format->findChild<QPushButton *>(QStringLiteral("secondSegment"));
    QVERIFY(mf && af && raw && jpg);
    QVERIFY(!mf->isChecked() && !af->isChecked());
    QVERIFY(!raw->isChecked() && !jpg->isChecked());
    QVERIFY(focus->findChild<QLabel *>()->text().contains(QStringLiteral("AF-S")));
    QVERIFY(format->findChild<QLabel *>()->text().contains(QStringLiteral("RAW + JPEG")));
    QCOMPARE(FakePropertyWrites(), 0);
    af->click();
    QTRY_VERIFY(af->isChecked());
    QCOMPARE(FakePropertyWrites(), 1);
    raw->click();
    QTRY_VERIFY(raw->isChecked());
    QCOMPARE(FakePropertyWrites(), 2);
    FakePropertyAccept(false);
    auto *sony = window.findChild<AstroSony::SonyCamera *>();
    QVERIFY(sony);
    QSignalSpy errors(sony, &AstroSony::CameraBackend::errorOccurred);
    jpg->click();
    QTRY_COMPARE(FakePropertyWrites(), 3);
    QVERIFY(raw->isChecked());
    QVERIFY(!jpg->isChecked());
    QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty(), 5000);
    QVERIFY(raw->isChecked());
    QVERIFY(!jpg->isChecked());
    auto *mode = window.findChild<QWidget *>(QStringLiteral("captureMode"));
    auto *single = mode->findChild<QPushButton *>(QStringLiteral("firstSegment"));
    auto *sequence = mode->findChild<QPushButton *>(QStringLiteral("secondSegment"));
    QVERIFY(single && sequence && single->isChecked());
    QTest::keyClick(sequence, Qt::Key_Space);
    QVERIFY(sequence->isChecked());
    const int writes = FakePropertyWrites();
    const QPoint local = af->rect().center();
    QWheelEvent wheel(QPointF(local), QPointF(af->mapToGlobal(local)), QPoint(), QPoint(0, -120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(af, &wheel);
    QCOMPARE(FakePropertyWrites(), writes);
    QVERIFY(af->isChecked());
    // Physical lens restrictions and externally selected unsupported formats
    // must be reported as actual readback, with no writable-looking choices.
    emit sony->propertiesChanged({
        {QStringLiteral("focus"), QStringLiteral("Focus mode"), QStringLiteral("AF-S"), {QStringLiteral("AF-S")}, false},
        {QStringLiteral("fileType"), QStringLiteral("File format"), QStringLiteral("HEIF"), {QStringLiteral("HEIF")}, false}
    });
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTRY_VERIFY((focus = window.findChild<QWidget *>(QStringLiteral("property_focus"))));
    QTRY_VERIFY((format = window.findChild<QWidget *>(QStringLiteral("property_fileType"))));
    mf = focus->findChild<QPushButton *>(QStringLiteral("firstSegment"));
    af = focus->findChild<QPushButton *>(QStringLiteral("secondSegment"));
    raw = format->findChild<QPushButton *>(QStringLiteral("firstSegment"));
    jpg = format->findChild<QPushButton *>(QStringLiteral("secondSegment"));
    QVERIFY(mf && af && raw && jpg);
    QVERIFY(!mf->isEnabled() && !af->isEnabled() && !raw->isEnabled() && !jpg->isEnabled());
    QVERIFY(!mf->isChecked() && !af->isChecked() && !raw->isChecked() && !jpg->isChecked());
    QVERIFY(format->findChild<QLabel *>()->text().contains(QStringLiteral("HEIF")));
    window.close();
    QTimer::singleShot(100, [] { FakeDisconnectedCode(0); });
    QTRY_VERIFY(!window.isVisible());
}

void SonyWindowTest::wheelDoesNotWriteCamera()
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("WheelSonyWindowTest"));
    FakeReset();
    FakePropertyReset();
    MainWindow window;
    window.resize(700, 400);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("sidebarScroll"));
    QVERIFY(cameras && connection && scroll);
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));
    QComboBox *iso = nullptr;
    QTRY_VERIFY((iso = window.findChild<QComboBox *>(QStringLiteral("property_iso"))) && iso->isEnabled());
    QTRY_VERIFY(scroll->verticalScrollBar()->maximum() > 0);
    scroll->ensureWidgetVisible(iso);
    iso->setFocus();
    QTRY_VERIFY(iso->hasFocus());
    const QString original = iso->currentText();
    const int writes = FakePropertyWrites();
    auto *bar = scroll->verticalScrollBar();
    const int before = bar->value();
    const int delta = before < bar->maximum() ? -120 : 120;
    const QPoint local = iso->rect().center();
    QWheelEvent wheel(QPointF(local), QPointF(iso->mapToGlobal(local)), QPoint(), QPoint(0, delta),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(iso, &wheel);
    QCoreApplication::processEvents();
    QCOMPARE(iso->currentText(), original);
    QCOMPARE(FakePropertyWrites(), writes);
    QVERIFY2(bar->value() != before, "Wheel over a camera property must scroll the sidebar");

    // A deliberate keyboard choice remains a camera property command.
    scroll->ensureWidgetVisible(iso);
    iso->setFocus();
    QTest::keyClick(iso, Qt::Key_Down);
    QTRY_COMPARE(FakePropertyWrites(), writes + 1);
    window.close();
    QTimer::singleShot(100, [] { FakeDisconnectedCode(0); });
    QTRY_VERIFY(!window.isVisible());
}

static bool hasRedPeaking(const QImage &image)
{
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor color = image.pixelColor(x, y);
            if (color.red() > 150 && color.red() > color.green() * 2 && color.red() > color.blue() * 2)
                return true;
        }
    }
    return false;
}

void SonyWindowTest::livePeakingOverlay()
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("PeakingWindowTest"));
    FakeReset();
    // The fake SDK serves this local JPEG; no camera or autofocus is involved.
    QImage input(160, 120, QImage::Format_RGB32);
    input.fill(Qt::black);
    for (int y = 0; y < input.height(); ++y)
        for (int x = 80; x < input.width(); ++x) input.setPixelColor(x, y, Qt::white);
    QByteArray bytes;
    QBuffer encoded(&bytes);
    QVERIFY(encoded.open(QIODevice::WriteOnly));
    QVERIFY(input.save(&encoded, "JPEG", 100));
    encoded.close();
    const QByteArray originalBytes = bytes;
    const QImage decoded = QImage::fromData(bytes);
    QVERIFY(!decoded.isNull());
    FakeMediaImage(reinterpret_cast<const unsigned char *>(bytes.constData()), int(bytes.size()));
    MainWindow window;
    window.resize(1366, 768);
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *peaking = window.findChild<QPushButton *>(QStringLiteral("focusPeakingButton"));
    auto *viewer = window.findChild<ImageViewer *>();
    auto *sony = window.findChild<AstroSony::SonyCamera *>();
    QVERIFY(cameras && connection && peaking && viewer && sony);
    auto *live = window.findChild<QPushButton *>(QStringLiteral("liveViewToggle"));
    QPushButton *latest = nullptr;
    for (auto *button : window.findChildren<QPushButton *>()) {
        if (button->text() == QStringLiteral("Latest image")) latest = button;
    }
    QVERIFY(live && latest);
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));
    QTRY_VERIFY(live->isEnabled());
    live->click();
    QVERIFY(!live->isChecked());
    QVERIFY(!peaking->isEnabled());
    QTRY_VERIFY_WITH_TIMEOUT(live->isChecked(), 5000);
    QVERIFY(peaking->isEnabled());
    peaking->click();
    QTRY_VERIFY_WITH_TIMEOUT(!viewer->pixmap().isNull(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(hasRedPeaking(viewer->grab().toImage()), 5000);
    QCOMPARE(viewer->pixmap().toImage().convertToFormat(QImage::Format_RGB32), decoded.convertToFormat(QImage::Format_RGB32));
    QCOMPARE(bytes, originalBytes);
    peaking->click();
    QTRY_VERIFY_WITH_TIMEOUT(!hasRedPeaking(viewer->grab().toImage()), 5000);

    // Switching to a captured preview clears the overlay, even for an image
    // with exactly the same dimensions as the live frame.
    peaking->click();
    QTRY_VERIFY_WITH_TIMEOUT(hasRedPeaking(viewer->grab().toImage()), 5000);
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString photograph = temporary.filePath(QStringLiteral("capture.jpg"));
    QVERIFY(input.save(photograph, "JPEG", 100));
    emit sony->fileTransferred(photograph);
    QTRY_VERIFY(latest->isEnabled());
    latest->click();
    QTRY_VERIFY_WITH_TIMEOUT(!hasRedPeaking(viewer->grab().toImage()), 5000);
    QVERIFY(!peaking->isChecked());
    QCOMPARE(bytes, originalBytes);
    window.close();
    QTimer::singleShot(100, [] { FakeDisconnectedCode(0); });
    QTRY_VERIFY(!window.isVisible());
}

void SonyWindowTest::liveViewConfirmationAndTimeout()
{
    FakeReset();
    FakePropertyReset();
    FakeMediaImage(nullptr, 0);
    MainWindow window;
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *live = window.findChild<QPushButton *>(QStringLiteral("liveViewToggle"));
    auto *peaking = window.findChild<QPushButton *>(QStringLiteral("focusPeakingButton"));
    auto *sony = window.findChild<AstroSony::SonyCamera *>();
    QVERIFY(cameras && connection && live && peaking && sony);
    QTRY_COMPARE(cameras->count(), 2);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));

    QImage frame(8, 8, QImage::Format_RGB32);
    frame.fill(Qt::black);
    live->click();
    QVERIFY(!live->isChecked());
    QVERIFY(!peaking->isEnabled());
    QVERIFY(live->toolTip().contains(QStringLiteral("cancel")));
    live->click(); // Cancel a pending start.
    emit sony->liveViewFrame(frame); // A late frame must not turn it on.
    QVERIFY(!live->isChecked());
    QVERIFY(!peaking->isEnabled());
    live->click();
    emit sony->liveViewFrame(frame);
    QVERIFY(live->isChecked());
    QVERIFY(peaking->isEnabled());
    live->click();
    QVERIFY(!live->isChecked());
    live->click();
    QTRY_VERIFY_WITH_TIMEOUT(live->toolTip().isEmpty(), 12000);
    QVERIFY(!live->isChecked());
    QVERIFY(!peaking->isEnabled());
    QVERIFY(window.statusBar()->currentMessage().contains(QStringLiteral("No live-view frame")));

    live->click();
    emit sony->liveViewFrame(frame);
    QVERIFY(live->isChecked());
    FakeSetCameraPresent(false);
    FakeDisconnectedCode(0x8207);
    QTRY_COMPARE(connection->text(), QStringLiteral("Cancel reconnect"));
    QVERIFY(!live->isChecked());
    QVERIFY(!peaking->isEnabled());
    connection->click();
    QTRY_COMPARE(connection->text(), QStringLiteral("Connect"));
    emit sony->liveViewFrame(frame);
    QVERIFY(!live->isChecked());

    window.close();
    QTRY_VERIFY(!window.isVisible());
}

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
    FakePropertyReset();
    FakeSwitchProperties(1, 2); // Show camera-reported MF and RAW in review screenshots.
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
        auto *captureMode = window.findChild<QWidget *>(QStringLiteral("captureMode"));
        QVERIFY(captureMode);
        auto *sequenceButton = captureMode->findChild<QPushButton *>(QStringLiteral("secondSegment"));
        QVERIFY(sequenceButton);
        sequenceButton->click();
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
            if (button->text() == QStringLiteral("Histogram")) button->setChecked(true);
        auto *crosshair = window.findChild<QPushButton *>(QStringLiteral("crosshairButton"));
        QVERIFY(crosshair);
        crosshair->setChecked(true);
        const QString requestedSize = qEnvironmentVariable("ASTROSONY_UI_SCREENSHOT_SIZE");
        if (!requestedSize.isEmpty()) {
            const QStringList dimensions = requestedSize.split(QLatin1Char('x'));
            QCOMPARE(dimensions.size(), 2);
            bool widthOk = false, heightOk = false;
            const int width = dimensions[0].toInt(&widthOk), height = dimensions[1].toInt(&heightOk);
            QVERIFY(widthOk && heightOk && width > 0 && height > 0);
            window.resize(width, height);
            QTest::qWait(100);
            QVERIFY(qAbs(window.width() - width) <= 1 && qAbs(window.height() - height) <= 1);
            QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("scaled-window.png"))));
        }
        if (qEnvironmentVariableIsEmpty("ASTROSONY_UI_SKIP_DESKTOP")) {
            window.showFullScreen();
            QTest::qWait(150);
            QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("sony-fake-desktop.png"))));
            window.showNormal();
            window.resize(1366, 768);
            QTest::qWait(100);
            QVERIFY(window.grab().save(QDir(reviewDirectory).filePath(QStringLiteral("sony-fake-1366x768.png"))));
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

void SonyWindowTest::responsiveSidebar()
{
    QStandardPaths::setTestModeEnabled(true);
    QApplication::setOrganizationName(QStringLiteral("AstroSonyTests"));
    QApplication::setApplicationName(QStringLiteral("ResponsiveSidebarTest"));
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    qApp->setStyleSheet(QString::fromUtf8(applicationStyle));

    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString destination = temporary.path() + QStringLiteral("/Astronomy observations with long folder name")
        + QStringLiteral("/Additional telescope and camera session folder")
        + QStringLiteral("/Another descriptive destination for photographs");
    QVERIFY(QDir().mkpath(destination));
    const QString settingsDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QVERIFY(QDir().mkpath(settingsDir));
    QFile settings(settingsDir + QStringLiteral("/settings.json"));
    QVERIFY(settings.open(QIODevice::WriteOnly | QIODevice::Truncate));
    settings.write(QJsonDocument(QJsonObject{{QStringLiteral("saveDirectory"), destination}}).toJson());
    settings.close();

    FakeReset();
    MainWindow window;
    window.show();
    auto *cameras = window.findChild<QComboBox *>(QStringLiteral("cameraCombo"));
    auto *connection = window.findChild<QPushButton *>(QStringLiteral("connectionButton"));
    auto *sony = window.findChild<AstroSony::SonyCamera *>();
    auto *scroll = window.findChild<QScrollArea *>(QStringLiteral("sidebarScroll"));
    auto *destinationLabel = window.findChild<QLabel *>(QStringLiteral("captureDestination"));
    QVERIFY(cameras && connection && sony && scroll && destinationLabel);
    QTRY_COMPARE(cameras->count(), 2);
    QPushButton *refresh = nullptr;
    for (auto *button : window.findChildren<QPushButton *>())
        if (button->text() == QStringLiteral("Refresh")) refresh = button;
    QVERIFY(refresh);
    cameras->setCurrentIndex(1);
    QTRY_VERIFY(connection->isEnabled());
    connection->click();
    QTRY_COMPARE(FakeConnectCount(), 1);
    FakeConnected();
    QTRY_COMPARE(connection->text(), QStringLiteral("Disconnect"));

    const QList<AstroSony::CameraProperty> properties{
        {QStringLiteral("shutter"), QStringLiteral("Shutter"), QStringLiteral("1/125"), {QStringLiteral("1/125")}, true},
        {QStringLiteral("iso"), QStringLiteral("ISO"), QStringLiteral("3200"), {QStringLiteral("3200")}, true}};
    emit sony->propertiesChanged(properties);
    auto *cameraZoom = window.findChild<QComboBox *>(QStringLiteral("cameraFocusZoom"));
    auto *shutter = window.findChild<QComboBox *>(QStringLiteral("property_shutter"));
    auto *imageScale = window.findChild<QComboBox *>(QStringLiteral("imageScale"));
    auto *crosshair = window.findChild<QPushButton *>(QStringLiteral("crosshairButton"));
    QVERIFY(shutter && imageScale && crosshair);
    QVERIFY(!cameraZoom);
    QVERIFY(!window.findChild<QComboBox *>(QStringLiteral("property_focusMagnification")));

    for (const QSize size : {QSize(1366, 768), QSize(1024, 600), QSize(900, 600), QSize(683, 384), QSize(640, 360)}) {
        const QSize available = window.screen()->availableGeometry().size();
        if (size.width() > available.width() || size.height() > available.height() - 40) continue;
        window.resize(size);
        QTest::qWait(30);
        emit sony->propertiesChanged(properties);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        auto *iso = window.findChild<QComboBox *>(QStringLiteral("property_iso"));
        QVERIFY(iso);
        QVERIFY(qAbs(window.width() - size.width()) <= 1 && qAbs(window.height() - size.height()) <= 1);
        QVERIFY2(cameras->width() >= 125, "The camera selector has collapsed");
        QVERIFY2(imageScale->width() >= 82, "The image-scale selector has collapsed");
        QVERIFY2(iso->width() >= 50, "The ISO selector has collapsed");
        const QRect scaleRect(imageScale->mapTo(&window, QPoint()), imageScale->size());
        const QRect crosshairRect(crosshair->mapTo(&window, QPoint()), crosshair->size());
        QVERIFY2(!scaleRect.intersects(crosshairRect), qPrintable(QStringLiteral("Image scale %1,%2 %3x%4 overlaps Crosshair %5,%6 %7x%8 at window %9x%10")
            .arg(scaleRect.x()).arg(scaleRect.y()).arg(scaleRect.width()).arg(scaleRect.height())
            .arg(crosshairRect.x()).arg(crosshairRect.y()).arg(crosshairRect.width()).arg(crosshairRect.height())
            .arg(size.width()).arg(size.height())));
        const QRect cameraRect(cameras->mapTo(&window, QPoint()), cameras->size());
        const QRect refreshRect(refresh->mapTo(&window, QPoint()), refresh->size());
        QVERIFY2(!cameraRect.intersects(refreshRect), "Camera selector overlaps Refresh");
        QWidget *sidebar = scroll->widget();
        QVERIFY(sidebar);
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        QVERIFY(sidebar->width() <= scroll->viewport()->width());
        QCOMPARE(destinationLabel->toolTip(), QDir::toNativeSeparators(destination));
        QVERIFY(destinationLabel->text().contains(QChar(0x2026)));
        QVERIFY(destinationLabel->fontMetrics().horizontalAdvance(destinationLabel->text()) <= destinationLabel->contentsRect().width());
        for (QWidget *child : sidebar->findChildren<QWidget *>()) {
            if (!child->isVisibleTo(sidebar)) continue;
            if (!qobject_cast<QLabel *>(child) && !qobject_cast<QAbstractButton *>(child)
                && !qobject_cast<QComboBox *>(child) && !qobject_cast<QSpinBox *>(child)) continue;
            const int left = child->mapTo(sidebar, QPoint(0, 0)).x();
            const int right = left + child->width();
            QVERIFY2(left >= 0 && right <= sidebar->width(), qPrintable(child->objectName() + QStringLiteral(" extends beyond the sidebar")));
        }
    }
    window.close();
    // The fake SDK requires the test to deliver its terminal callback.
    QTimer::singleShot(100, [] { FakeDisconnectedCode(0); });
    QTRY_VERIFY(!window.isVisible());
}

QTEST_MAIN(SonyWindowTest)
#include "test_sonywindow.moc"
