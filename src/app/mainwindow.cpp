#include "mainwindow.h"
#include "imageviewer.h"
#include "core/capturesequence.h"
#include "core/imagepreview.h"
#include "core/simulatedcamera.h"
#ifdef ASTROSONY_HAS_SONY_SDK
#include "core/sonycamera.h"
#endif

#include <QCloseEvent>
#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

using namespace AstroSony;

namespace {
// Draw a small, high-contrast indicator consistently on all desktop platforms.
class CameraComboBox final : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isEnabled() ? QColor(QStringLiteral("#c6cbd1")) : QColor(QStringLiteral("#626770")));
        const QPointF center(width() - 12.0, height() / 2.0);
        painter.drawPolygon(QPolygonF{center + QPointF(-4, -2), center + QPointF(4, -2), center + QPointF(0, 2)});
    }
};

QLabel *label(const QString &text, const char *style = nullptr)
{
    auto *result = new QLabel(text);
    if (style) result->setObjectName(QString::fromLatin1(style));
    return result;
}

void refreshPropertyCombo(QComboBox *control, const CameraProperty &property, bool enabled)
{
    // A non-editable combo cannot display a current value absent from its
    // items. Do not substitute an advertised value for the camera's readback.
    const bool currentIsChoice = property.choices.contains(property.value);
    const QStringList choices = currentIsChoice ? property.choices : QStringList{property.value};
    QStringList existing;
    for (int i = 0; i < control->count(); ++i) existing.append(control->itemText(i));
    if (existing != choices) {
        control->clear();
        control->addItems(choices);
    }
    control->setCurrentText(property.value);
    control->setEnabled(enabled && currentIsChoice);
}

QString dataDirectory()
{
    const auto path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(path);
    return path;
}

qint64 shutterDurationMs(const QString &value, int bulbSeconds)
{
    if (value == QLatin1String("BULB")) return qint64(bulbSeconds) * 1000;
    const auto parts = value.split(QLatin1Char('/'));
    bool ok = false;
    if (parts.size() == 2) {
        const double numerator = parts.at(0).toDouble(&ok);
        if (!ok) return 0;
        const double denominator = parts.at(1).toDouble(&ok);
        return ok && denominator > 0 ? qMax<qint64>(1, qRound64(numerator * 1000 / denominator)) : 0;
    }
    QString seconds = value;
    if (seconds.endsWith(QLatin1String(" s"))) seconds.chop(2);
    const double duration = seconds.toDouble(&ok);
    return ok && duration > 0 ? qRound64(duration * 1000) : 0;
}
}

MainWindow::MainWindow(QWidget *parent, bool enableSony)
    : QMainWindow(parent), camera_(nullptr), simulator_(new SimulatedCamera(this)), sony_(nullptr),
      propertiesLayout_(new QFormLayout),
      cameras_(new CameraComboBox), connectionButton_(new QPushButton(tr("Connect"))),
      refreshButton_(new QPushButton(tr("Refresh"))),
      captureButton_(new QPushButton(tr("Capture simulated frame"))), cancelButton_(new QPushButton(tr("Cancel"))),
      liveButton_(new QPushButton(tr("Start live view"))), sonyCaptureButton_(new QPushButton(tr("Capture image"))),
      destinationButton_(new QPushButton(tr("Choose save folder"))),
      sequenceStopButton_(new QPushButton(tr("Stop"))), latestButton_(new QPushButton(tr("Latest image"))),
      duration_(new QSpinBox), bulbDuration_(new QSpinBox), frameCount_(new QSpinBox), interval_(new QSpinBox),
      captureMode_(new CameraComboBox), frameType_(new CameraComboBox), sonyAcquisitionLayout_(new QFormLayout),
      simulatorExposure_(new QWidget), sonyControls_(new QWidget), status_(label(tr("Disconnected"), "muted")),
      backendLabel_(label(tr("SIMULATION"), "simulation")), description_(label(tr("Simulated camera controls"), "muted")),
      note_(label(tr("Synthetic preview only · No files saved"), "muted")),
      destinationLabel_(label(tr("No save folder selected"), "muted")),
      sequenceStatus_(label(tr("Ready"), "muted")),
      statusKind_(label(tr("SIMULATOR"), "simulation")), statusDetail_(label(tr("No physical camera connected"), "muted")),
      viewerTitle_(label(tr("IMAGE VIEWER"), "viewerTitle")), viewer_(new ImageViewer),
      progressText_(label(tr("Ready"), "muted")), progress_(new QProgressBar),
      logView_(new QPlainTextEdit), progressTimer_(new QTimer(this)),
      sequence_(new CaptureSequence(this)), imagePreview_(new ImagePreview(this))
{
    setWindowTitle(tr("AstroSony"));
    resize(1280, 800);
    setMinimumSize(700, 400);
    cameras_->setObjectName(QStringLiteral("cameraCombo"));
    connectionButton_->setObjectName(QStringLiteral("connectionButton"));
    captureButton_->setObjectName(QStringLiteral("captureButton"));
    cancelButton_->setObjectName(QStringLiteral("cancelButton"));
    duration_->setObjectName(QStringLiteral("durationSpinBox"));
    status_->setProperty("testId", QStringLiteral("connectionStatus"));
    viewer_->setProperty("testId", QStringLiteral("imageViewer"));
    viewer_->setObjectName(QStringLiteral("viewerHint"));
    viewer_->setText(tr("Connect the simulated camera to begin"));
    viewerTitle_->setProperty("testId", QStringLiteral("viewerTitle"));
    progressText_->setProperty("testId", QStringLiteral("progressText"));
    progress_->setObjectName(QStringLiteral("captureProgress"));

    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto *toolbar = new QFrame;
    toolbar->setObjectName(QStringLiteral("toolbar"));
    auto *top = new QHBoxLayout(toolbar);
    top->setContentsMargins(20, 10, 18, 10);
    top->setSpacing(12);
    top->addWidget(label(QStringLiteral("ASTROSONY"), "brand"));
    top->addSpacing(20);
    cameras_->setMinimumWidth(200);
    cameras_->setToolTip(tr("Select a discovered camera or the explicitly labeled simulator."));
    top->addWidget(cameras_);
    top->addWidget(refreshButton_);
    top->addWidget(connectionButton_);
    top->addWidget(status_);
    top->addStretch();
    top->addWidget(backendLabel_);
    auto *logButton = new QPushButton(tr("Diagnostic log"));
    top->addWidget(logButton);
    root->addWidget(toolbar);

    auto *body = new QHBoxLayout;
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    auto *viewerFrame = new QFrame;
    viewerFrame->setObjectName(QStringLiteral("viewer"));
    auto *viewerLayout = new QVBoxLayout(viewerFrame);
    viewerLayout->setContentsMargins(18, 15, 18, 18);
    auto *viewerTools = new QHBoxLayout;
    viewerTools->addWidget(viewerTitle_);
    viewerTools->addStretch();
    latestButton_->setEnabled(false);
    auto *fitButton = new QPushButton(tr("Fit"));
    auto *actualButton = new QPushButton(tr("1:1"));
    viewerTools->addWidget(latestButton_);
    viewerTools->addWidget(fitButton);
    viewerTools->addWidget(actualButton);
    viewerLayout->addLayout(viewerTools);
    connect(fitButton, &QPushButton::clicked, viewer_, &ImageViewer::fitToWindow);
    connect(actualButton, &QPushButton::clicked, viewer_, &ImageViewer::actualPixels);
    viewer_->setAlignment(Qt::AlignCenter);
    viewer_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    viewerLayout->addWidget(viewer_, 1);
    body->addWidget(viewerFrame, 1);

    auto *sidebar = new QFrame;
    sidebar->setObjectName(QStringLiteral("sidebar"));
    auto *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(20, 18, 20, 16);
    side->setSpacing(10);
    side->addWidget(label(tr("CAMERA"), "section"));
    side->addWidget(description_);
    propertiesLayout_->setContentsMargins(0, 4, 0, 4);
    propertiesLayout_->setHorizontalSpacing(14);
    propertiesLayout_->setVerticalSpacing(10);
    propertiesLayout_->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    side->addLayout(propertiesLayout_);
    auto *exposurePanel = new QVBoxLayout(simulatorExposure_);
    simulatorExposure_->setObjectName(QStringLiteral("simulatorExposure"));
    exposurePanel->setContentsMargins(0, 0, 0, 0);
    exposurePanel->setSpacing(10);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color: #292c31;"));
    exposurePanel->addWidget(line);
    exposurePanel->addWidget(label(tr("SIMULATED EXPOSURE"), "section"));
    duration_->setRange(1, 86400);
    duration_->setValue(1);
    duration_->setSuffix(tr(" s"));
    duration_->setToolTip(tr("Duration of the simulated exposure in seconds."));
    auto *exposureLayout = new QFormLayout;
    exposureLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    exposureLayout->addRow(tr("Duration"), duration_);
    exposurePanel->addLayout(exposureLayout);
    captureButton_->setObjectName(QStringLiteral("primary"));
    exposurePanel->addWidget(captureButton_);
    exposurePanel->addWidget(cancelButton_);
    progress_->setRange(0, 1000);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(4);
    exposurePanel->addWidget(progressText_);
    exposurePanel->addWidget(progress_);
    side->addWidget(simulatorExposure_);
    auto *sonyLayout = new QVBoxLayout(sonyControls_);
    sonyLayout->setContentsMargins(0, 4, 0, 0);
    sonyLayout->setSpacing(8);
    sonyLayout->addWidget(liveButton_);
    sonyLayout->addWidget(destinationButton_);
    destinationLabel_->setWordWrap(true);
    sonyLayout->addWidget(destinationLabel_);
    captureMode_->addItems({tr("Single"), tr("Sequence")});
    frameType_->addItems({tr("Light"), tr("Dark"), tr("Flat"), tr("Bias"), tr("Dark flat")});
    frameCount_->setRange(1, 9999);
    frameCount_->setValue(1);
    interval_->setRange(0, 86400);
    interval_->setSuffix(tr(" s"));
    bulbDuration_->setRange(1, 86400);
    bulbDuration_->setValue(60);
    bulbDuration_->setSuffix(tr(" s"));
    sonyAcquisitionLayout_->setVerticalSpacing(7);
    sonyAcquisitionLayout_->addRow(tr("Capture"), captureMode_);
    sonyAcquisitionLayout_->addRow(tr("Frame type"), frameType_);
    sonyAcquisitionLayout_->addRow(tr("BULB duration"), bulbDuration_);
    sonyAcquisitionLayout_->addRow(tr("Frames"), frameCount_);
    sonyAcquisitionLayout_->addRow(tr("Delay"), interval_);
    sonyAcquisitionLayout_->setRowVisible(bulbDuration_, false);
    sonyAcquisitionLayout_->setRowVisible(frameCount_, false);
    sonyAcquisitionLayout_->setRowVisible(interval_, false);
    sonyLayout->addLayout(sonyAcquisitionLayout_);
    sonyLayout->addWidget(sonyCaptureButton_);
    sequenceStopButton_->setEnabled(false);
    sonyLayout->addWidget(sequenceStopButton_);
    sequenceStatus_->setWordWrap(true);
    sonyLayout->addWidget(sequenceStatus_);
    auto *sequenceProgress = new QProgressBar;
    sequenceProgress->setObjectName(QStringLiteral("sequenceProgress"));
    sequenceProgress->setRange(0, 1000);
    sequenceProgress->setTextVisible(false);
    sequenceProgress->setFixedHeight(4);
    sonyLayout->addWidget(sequenceProgress);
    connect(captureMode_, &QComboBox::currentIndexChanged, this, [this](int index) {
        sonyAcquisitionLayout_->setRowVisible(frameCount_, index == 1);
        sonyAcquisitionLayout_->setRowVisible(interval_, index == 1);
        sonyCaptureButton_->setText(index == 1 ? tr("Start sequence") : tr("Capture image"));
    });
    side->addWidget(sonyControls_);
    sonyControls_->setVisible(false);
    liveButton_->setEnabled(false);
    sonyCaptureButton_->setEnabled(false);
    side->addStretch();
    note_->setWordWrap(true);
    side->addWidget(note_);
    auto *sideScroll = new QScrollArea;
    sideScroll->setObjectName(QStringLiteral("sidebarScroll"));
    sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setWidgetResizable(true);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->setMinimumWidth(270);
    sideScroll->setMaximumWidth(320);
    sideScroll->setWidget(sidebar);
    body->addWidget(sideScroll);
    root->addLayout(body, 1);
    setCentralWidget(central);
    statusBar()->addWidget(statusKind_);
    statusBar()->addWidget(statusDetail_);

    auto *dialog = new QDialog(this);
    dialog->setWindowTitle(tr("Diagnostic log"));
    dialog->resize(700, 420);
    auto *dialogLayout = new QVBoxLayout(dialog);
    logView_->setReadOnly(true);
    dialogLayout->addWidget(logView_);
    connect(logButton, &QPushButton::clicked, dialog, &QDialog::show);
    connect(connectionButton_, &QPushButton::clicked, this, [this] {
        if (!shutdownRequested_ && camera_ == sony_ && sonyReconnecting_) {
            sonyCancelPending_ = true;
            status_->setText(tr("Cancelling reconnection..."));
            updateConnectionControls();
            sony_->disconnectCamera();
            QTimer::singleShot(5000, this, [this] {
                if (!shutdownRequested_ && sonyCancelPending_ && sonyReconnecting_) {
                    status_->setText(tr("Waiting for Sony SDK to cancel; close and restart if it remains unresponsive."));
                    log(tr("Reconnection cancellation is waiting for the Sony SDK."));
                }
            });
            return;
        }
        if (shutdownRequested_ || !camera_ || connectionPending_) return;
        if (!connected_ && camera_ == sony_)
            log(tr("Connecting to Sony camera: %1.").arg(cameras_->currentText()));
        connectionPending_ = true;
        connectionButton_->setEnabled(false);
        cameras_->setEnabled(false);
        refreshButton_->setEnabled(false);
        status_->setText(connected_ ? tr("Disconnecting…") : tr("Connecting…"));
        if (!connected_ && camera_ == sony_) {
            const auto attempt = ++sonyConnectionAttempt_;
            QTimer::singleShot(20000, this, [this, attempt] {
                if (!shutdownRequested_ && attempt == sonyConnectionAttempt_ && connectionPending_ && sonyBusy_) {
                    status_->setText(tr("Sony SDK is not responding; close and restart AstroSony."));
                    log(tr("Sony connection request has not returned; SDK resources remain reserved."));
                }
            });
        }
        if (connected_) camera_->disconnectCamera();
        else camera_->connectCamera(cameras_->currentData().toString());
    });
    connect(refreshButton_, &QPushButton::clicked, this, &MainWindow::discoverCameras);
    connect(cameras_, &QComboBox::currentIndexChanged, this, [this] { updateSelection(); });
    connect(captureButton_, &QPushButton::clicked, this, [this] {
        if (!shutdownRequested_) simulator_->capture(duration_->value() * 1000);
    });
    connect(cancelButton_, &QPushButton::clicked, simulator_, &CameraBackend::cancelCapture);
    connect(simulator_, &CameraBackend::captureStarted, this, [this](int duration) {
        capturing_ = true;
        captureDurationMs_ = duration;
        captureTimer_.start();
        captureButton_->setEnabled(false);
        duration_->setEnabled(false);
        cancelButton_->setEnabled(true);
        for (auto *control : propertyControls_) control->setEnabled(false);
        progress_->setValue(0);
        progressText_->setText(tr("Simulated exposure in progress"));
        progressTimer_->start(100);
        log(tr("Simulated exposure started (%1 s).").arg(duration / 1000.0));
    });
    const auto finish = [this] {
        capturing_ = false;
        progressTimer_->stop();
        captureButton_->setEnabled(connected_);
        duration_->setEnabled(connected_);
        cancelButton_->setEnabled(false);
        for (auto *control : propertyControls_) control->setEnabled(connected_);
    };
    connect(simulator_, &CameraBackend::captureFinished, this, [this, finish](const QByteArray &data) {
        finish();
        if (!image_.loadFromData(data)) {
            progressText_->setText(tr("Preview could not be decoded"));
            log(tr("Failed to decode simulated preview."));
            return;
        }
        progress_->setValue(1000);
        progressText_->setText(tr("Simulated exposure complete"));
        viewerTitle_->setText(tr("SIMULATED CAPTURE · SYNTHETIC PREVIEW"));
        displayImage();
        log(tr("Simulated exposure complete; preview held in memory."));
    });
    connect(simulator_, &CameraBackend::captureCancelled, this, [this, finish] {
        finish();
        progress_->setValue(0);
        progressText_->setText(tr("Exposure cancelled"));
        log(tr("Simulated exposure cancelled."));
    });
    connect(progressTimer_, &QTimer::timeout, this, [this] {
        const auto elapsed = captureTimer_.elapsed();
        progress_->setValue(static_cast<int>(std::min<qint64>(1000, elapsed * 1000 / captureDurationMs_)));
    });
    captureButton_->setEnabled(false);
    cancelButton_->setEnabled(false);
    duration_->setEnabled(false);
    restoreWindow();
    connect(imagePreview_, &ImagePreview::ready, this, [this](const QImage &preview, const QString &path) {
        latestImage_ = QPixmap::fromImage(preview);
        latestPath_ = path;
        latestButton_->setEnabled(!latestImage_.isNull());
        if (!sonyLiveRequested_ && camera_ == sony_) {
            image_ = latestImage_;
            viewerTitle_->setText(tr("LATEST CAPTURE · %1").arg(QFileInfo(path).fileName()));
            displayImage();
        }
    });
    connect(imagePreview_, &ImagePreview::failed, this, [this](const QString &path, const QString &reason) {
        latestImage_ = QPixmap();
        latestButton_->setEnabled(false);
        log(tr("Preview unavailable for %1: %2").arg(path, reason));
        if (!sonyLiveRequested_ && camera_ == sony_) {
            image_ = QPixmap();
            viewer_->setText(tr("Captured file saved; preview unavailable"));
        }
    });
    connect(latestButton_, &QPushButton::clicked, this, [this] {
        if (latestImage_.isNull()) return;
#ifdef ASTROSONY_HAS_SONY_SDK
        if (sony_ && sonyLiveRequested_) static_cast<SonyCamera *>(sony_)->stopLiveView();
#endif
        sonyLiveRequested_ = false;
        liveButton_->setText(tr("Start live view"));
        image_ = latestImage_;
        viewerTitle_->setText(tr("LATEST CAPTURE · %1").arg(QFileInfo(latestPath_).fileName()));
        displayImage();
    });
    attachBackend(simulator_, true);
#ifdef ASTROSONY_HAS_SONY_SDK
    if (enableSony) {
        auto *sony = new SonyCamera(this);
        sony_ = sony;
        attachBackend(sony_, false);
        connect(destinationButton_, &QPushButton::clicked, this, [this] {
            const auto directory = QFileDialog::getExistingDirectory(this, tr("Choose capture folder"), saveDirectory_);
            if (directory.isEmpty()) return;
            saveDirectory_ = directory;
            destinationLabel_->setText(QDir::toNativeSeparators(directory));
            destinationLabel_->setToolTip(QDir::toNativeSeparators(directory));
            sonyCaptureButton_->setEnabled(connected_ && camera_ == sony_ && !sonyCapturePending_);
        });
        connect(liveButton_, &QPushButton::clicked, this, [this, sony] {
            if (!connected_ || camera_ != sony_) return;
            sonyLiveRequested_ = !sonyLiveRequested_;
            liveButton_->setText(sonyLiveRequested_ ? tr("Stop live view") : tr("Start live view"));
            if (sonyLiveRequested_) {
                viewerTitle_->setText(tr("LIVE VIEW"));
                viewer_->setText(tr("Waiting for live view…"));
                sony->startLiveView();
            } else {
                sony->stopLiveView();
                if (!latestImage_.isNull()) {
                    image_ = latestImage_;
                    viewerTitle_->setText(tr("LATEST CAPTURE · %1").arg(QFileInfo(latestPath_).fileName()));
                    displayImage();
                }
            }
        });
        connect(sonyCaptureButton_, &QPushButton::clicked, this, [this] {
            if (!connected_ || camera_ != sony_ || saveDirectory_.isEmpty() || sequence_->active()) return;
            const int frames = captureMode_->currentIndex() == 1 ? frameCount_->value() : 1;
            const qint64 exposure = shutterDurationMs(confirmedPropertyValues_.value(QStringLiteral("shutter")), bulbDuration_->value());
            sequenceExposureMs_ = exposure;
            log(tr("Starting %1 capture(s), frame type %2 (informational).").arg(frames).arg(frameType_->currentText()));
            if (sequence_->start(frames, interval_->value() * 1000, exposure)) {
                sonyCaptureButton_->setEnabled(false);
                liveButton_->setEnabled(false);
                sequenceStopButton_->setEnabled(true);
                captureMode_->setEnabled(false);
                frameType_->setEnabled(false);
                frameCount_->setEnabled(false);
                interval_->setEnabled(false);
                bulbDuration_->setEnabled(false);
                destinationButton_->setEnabled(false);
                for (auto *control : propertyControls_) control->setEnabled(false);
            }
        });
        connect(sequenceStopButton_, &QPushButton::clicked, sequence_, &CaptureSequence::stop);
        connect(sequence_, &CaptureSequence::captureRequested, this, [this, sony] {
            if (!connected_ || camera_ != sony_) { sequence_->interrupted(); return; }
            liveButton_->setEnabled(false);
            sony->captureToDirectory(saveDirectory_, bulbDuration_->value());
        });
        connect(sequence_, &CaptureSequence::cancelRequested, sony, &SonyCamera::cancelCapture);
        connect(sony, &SonyCamera::captureOutcome, sequence_, &CaptureSequence::captureResult);
        connect(sequence_, &CaptureSequence::progressChanged, this,
                [this, sequenceProgress](int current, int completed, int total, qint64 exposureRemaining, qint64 estimate) {
            sequenceProgress->setValue(total ? completed * 1000 / total : 0);
            sequenceStatus_->setText(tr("Frame %1/%2 · Completed %3 · Elapsed %4 s · Remaining %5 s · ETA at least %6 s + transfer")
                .arg(current).arg(total).arg(completed).arg(qMax<qint64>(0, sequenceExposureMs_ - exposureRemaining) / 1000)
                .arg((exposureRemaining + 999) / 1000).arg((estimate + 999) / 1000));
        });
        connect(sequence_, &CaptureSequence::finished, this, [this](bool, const QString &reason) {
            sequenceStopButton_->setEnabled(false);
            sonyCaptureButton_->setEnabled(!shutdownRequested_ && connected_ && camera_ == sony_ && !sonyCapturePending_ && !saveDirectory_.isEmpty());
            captureMode_->setEnabled(!shutdownRequested_);
            frameType_->setEnabled(!shutdownRequested_);
            frameCount_->setEnabled(!shutdownRequested_);
            interval_->setEnabled(!shutdownRequested_);
            bulbDuration_->setEnabled(!shutdownRequested_);
            destinationButton_->setEnabled(!shutdownRequested_);
            for (auto it = propertyControls_.cbegin(); it != propertyControls_.cend(); ++it)
                it.value()->setEnabled(!shutdownRequested_ && connected_ && propertySelectable_.value(it.key()));
            sequenceStatus_->setText(reason);
            log(reason);
        });
        connect(sony, &SonyCamera::liveViewFrame, this, [this, sony](const QImage &frame) {
            if (!shutdownRequested_ && camera_ == sony_ && connected_ && sonyLiveRequested_) {
                image_ = QPixmap::fromImage(frame);
                viewerTitle_->setText(tr("LIVE VIEW"));
                displayImage();
            }
            sony->acknowledgeLiveViewFrame();
        });
        connect(sony, &SonyCamera::fileTransferred, this, [this](const QString &path) {
            log(tr("Camera file transferred: %1").arg(path));
            statusBar()->showMessage(tr("Camera file saved: %1").arg(QFileInfo(path).fileName()), 8000);
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QLatin1String("arw") || suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg"))
                imagePreview_->load(path);
        });
        connect(sony, &SonyCamera::captureStateChanged, this, [this](bool pending, const QString &message) {
            sonyCapturePending_ = pending;
            sonyCaptureButton_->setEnabled(!shutdownRequested_ && camera_ == sony_ && connected_ && !pending && !sequence_->active() && !saveDirectory_.isEmpty());
            liveButton_->setEnabled(!shutdownRequested_ && camera_ == sony_ && connected_ && !pending);
            if (!message.isEmpty()) {
                statusBar()->showMessage(message, 10000);
                log(message);
            }
        });
        connect(sony, &SonyCamera::shutdownFinished, this, [this] {
            finishSonyShutdown(true);
        });
        connect(sony, &SonyCamera::shutdownDeferred, this, [this] {
            finishSonyShutdown(false);
        });
        connect(sony, &SonyCamera::operationBusyChanged, this, [this](bool busy) {
            sonyBusy_ = busy;
            if (!busy) {
                if (sonyDiscoveryPending_) {
                    sonyDiscoveryPending_ = false;
                    refreshButton_->setText(tr("Refresh"));
                }
                if (camera_ == sony_ && connectionPending_) {
                    connectionPending_ = false;
                }
            }
            if (shutdownRequested_) {
                status_->setText(tr("Closing · waiting for Sony SDK"));
                return;
            }
            updateConnectionControls();
        });
        connect(sony, &SonyCamera::reconnectionChanged, this, [this](bool active) {
            sonyReconnecting_ = active;
            if (!active) sonyCancelPending_ = false;
            updateConnectionControls();
        });
        connect(sony, &SonyCamera::statusChanged, this, [this](const QString &message) {
            if (!shutdownRequested_ && camera_ == sony_) status_->setText(message);
        });
        connect(sony, &SonyCamera::diagnosticMessage, this, [this](const QString &message) {
            log(message);
        });
    }
#else
    Q_UNUSED(enableSony);
#endif
    log(tr("AstroSony started."));
    discoverCameras();
}

void MainWindow::discoverCameras()
{
    if (shutdownRequested_ || connected_ || connectionPending_ || sonyDiscoveryPending_ || sonyReconnecting_) return;
    simulator_->discover();
    if (sony_) {
        sonyDiscoveryPending_ = true;
        refreshButton_->setEnabled(false);
        refreshButton_->setText(tr("Scanning…"));
        sony_->discover();
    }
}

void MainWindow::attachBackend(CameraBackend *backend, bool simulated)
{
    connect(backend, &CameraBackend::camerasDiscovered, this, [this, simulated](const QList<CameraInfo> &devices) {
        if (connected_ || connectionPending_ || sonyReconnecting_) {
            if (!simulated) log(tr("Sony scan completed while a connection was active; refresh after disconnecting."));
            return;
        }
        const QString selectedId = cameras_->currentData().toString();
        const bool selectedSimulated = cameras_->currentData(Qt::UserRole + 1).toBool();
        {
            const QSignalBlocker blocker(cameras_);
            for (int i = cameras_->count() - 1; i >= 0; --i)
                if (cameras_->itemData(i, Qt::UserRole + 1).toBool() == simulated) cameras_->removeItem(i);
            for (const auto &device : devices) {
                cameras_->addItem(device.name, device.id);
                cameras_->setItemData(cameras_->count() - 1, simulated, Qt::UserRole + 1);
            }
            for (int i = 0; i < cameras_->count(); ++i)
                if (cameras_->itemData(i).toString() == selectedId &&
                    cameras_->itemData(i, Qt::UserRole + 1).toBool() == selectedSimulated)
                    cameras_->setCurrentIndex(i);
        }
        log(simulated ? tr("Discovered %1 simulated camera(s).").arg(devices.size())
                      : tr("Discovered %1 Sony USB camera(s).").arg(devices.size()));
        updateSelection();
    });
    connect(backend, &CameraBackend::connectionChanged, this, [this, backend, simulated](bool connected) {
        if (camera_ != backend) return;
        connected_ = connected;
        if (!connected && !simulated) sequence_->interrupted();
        if (simulated) connectionPending_ = false;
        status_->setText(shutdownRequested_ ? tr("Closing · waiting for Sony SDK")
                           : connected ? (simulated ? tr("Connected · simulated") : tr("Connected · Sony")) : tr("Disconnected"));
        updateConnectionControls();
        captureButton_->setEnabled(!shutdownRequested_ && simulated && connected && !capturing_);
        duration_->setEnabled(!shutdownRequested_ && simulated && connected && !capturing_);
        liveButton_->setEnabled(!shutdownRequested_ && !simulated && connected && !sonyCapturePending_);
        sonyCaptureButton_->setEnabled(!shutdownRequested_ && !simulated && connected && !sonyCapturePending_ && !sequence_->active() && !saveDirectory_.isEmpty());
        if (!connected && !simulated && !sonyReconnecting_) {
            sonyLiveRequested_ = false;
            liveButton_->setText(tr("Start live view"));
        }
        if (!connected) updateProperties({});
        if (image_.isNull()) viewer_->setText(connected && simulated ? tr("Capture a simulated frame to preview it here")
                                                    : connected ? tr("Start live view to preview the camera")
                                                                : tr("Connect the selected camera to begin"));
        log(simulated ? (connected ? tr("Simulated camera connected.") : tr("Simulated camera disconnected."))
                      : (connected ? tr("Sony camera connected.") : tr("Sony camera disconnected.")));
    });
    connect(backend, &CameraBackend::propertiesChanged, this, [this, backend](const QList<CameraProperty> &properties) {
        if (camera_ == backend) updateProperties(properties);
    });
    connect(backend, &CameraBackend::errorOccurred, this, [this](const QString &message) {
        statusBar()->showMessage(message, 8000);
        log(tr("Error: %1").arg(message));
    });
}

void MainWindow::updateSelection()
{
    if (shutdownRequested_ || connected_ || connectionPending_ || sonyReconnecting_) return;
    const bool valid = cameras_->currentIndex() >= 0;
    const bool simulated = valid && cameras_->currentData(Qt::UserRole + 1).toBool();
    CameraBackend *selected = valid ? (simulated ? simulator_ : sony_) : nullptr;
    if (camera_ != selected) {
        image_ = QPixmap();
        viewer_->clear();
        viewerTitle_->setText(tr("IMAGE VIEWER"));
        progress_->setValue(0);
        progressText_->setText(tr("Ready"));
        updateProperties({});
    }
    camera_ = selected;
    updateConnectionControls();
    backendLabel_->setText(simulated ? tr("SIMULATION") : tr("SONY USB"));
    statusKind_->setText(simulated ? tr("SIMULATOR") : tr("SONY USB"));
    statusDetail_->setText(simulated ? tr("No physical camera connected") : tr("Physical camera selected"));
    description_->setText(simulated ? tr("Simulated camera controls") : tr("Sony camera connection"));
    note_->setText(simulated ? tr("Synthetic preview only · No files saved")
                             : tr("Camera-supported settings are shown when connected."));
    viewer_->setText(simulated ? tr("Connect the simulated camera to begin") : tr("Connect the selected Sony camera to begin"));
    simulatorExposure_->setVisible(simulated);
    sonyControls_->setVisible(!simulated && sony_);
}

void MainWindow::updateConnectionControls()
{
    const bool retrying = camera_ == sony_ && sonyReconnecting_;
    connectionButton_->setText(retrying ? tr("Cancel reconnect") : connected_ ? tr("Disconnect") : tr("Connect"));
    connectionButton_->setEnabled(!shutdownRequested_ && camera_ &&
        (retrying ? !sonyCancelPending_ : !sonyBusy_ && !connectionPending_));
    const bool selectable = !shutdownRequested_ && !connected_ && !connectionPending_ && !sonyBusy_ && !retrying;
    cameras_->setEnabled(selectable);
    refreshButton_->setEnabled(selectable);
}

void MainWindow::finishSonyShutdown(bool clean)
{
    if (!shutdownRequested_ || shutdownFinished_) return;
    shutdownFinished_ = true;
    log(clean ? tr("Sony SDK shutdown complete.")
              : tr("Sony SDK cleanup did not finish; remaining resources are retained until process exit."));
    close();
}

void MainWindow::updateProperties(const QList<CameraProperty> &properties)
{
    bool bulb = false;
    for (const auto &property : properties)
        if (property.id == QLatin1String("shutter") && property.value == QLatin1String("BULB")) bulb = true;
    sonyAcquisitionLayout_->setRowVisible(bulbDuration_, bulb);
    QStringList schema;
    for (const auto &property : properties)
        schema.append(property.id + QChar(0x1f) + property.label + QChar(0x1f)
                      + (property.writable ? QLatin1String("w") : QLatin1String("r")));
    if (schema == propertySchema_) {
        for (const auto &property : properties) {
            confirmedPropertyValues_.insert(property.id, property.value);
            propertySelectable_.insert(property.id, property.writable && property.choices.contains(property.value));
            if (auto *control = propertyControls_.value(property.id, nullptr)) {
                const QSignalBlocker blocker(control);
                refreshPropertyCombo(control, property, !capturing_ && !shutdownRequested_ && !sequence_->active());
            } else if (auto *value = propertyValues_.value(property.id, nullptr)) {
                value->setText(property.value);
            }
        }
        return;
    }
    while (auto *item = propertiesLayout_->takeAt(0)) {
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    propertyControls_.clear();
    propertyValues_.clear();
    confirmedPropertyValues_.clear();
    propertySelectable_.clear();
    propertySchema_ = schema;
    for (const auto &property : properties) {
        confirmedPropertyValues_.insert(property.id, property.value);
        propertySelectable_.insert(property.id, property.writable && property.choices.contains(property.value));
        if (property.writable) {
            auto *control = new CameraComboBox;
            control->setObjectName(QStringLiteral("property_") + property.id);
            refreshPropertyCombo(control, property, !capturing_ && !shutdownRequested_ && !sequence_->active());
            propertiesLayout_->addRow(property.label, control);
            propertyControls_.insert(property.id, control);
            connect(control, &QComboBox::currentTextChanged, this, [this, control, id = property.id](const QString &value) {
                // Show only a value confirmed by the backend. A physical
                // camera may reject or delay an otherwise valid request.
                const QSignalBlocker blocker(control);
                control->setCurrentText(confirmedPropertyValues_.value(id));
                camera_->setProperty(id, value);
            });
        } else {
            auto *value = label(property.value, "muted");
            propertyValues_.insert(property.id, value);
            propertiesLayout_->addRow(property.label, value);
        }
    }
}

void MainWindow::displayImage()
{
    if (!image_.isNull()) viewer_->setPixmap(image_);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
#ifdef ASTROSONY_HAS_SONY_SDK
    if (sony_ && !shutdownFinished_) {
        event->ignore();
        if (!shutdownRequested_) {
            shutdownRequested_ = true;
            sequence_->interrupted();
            connectionButton_->setEnabled(false);
            cameras_->setEnabled(false);
            refreshButton_->setEnabled(false);
            captureButton_->setEnabled(false);
            cancelButton_->setEnabled(false);
            duration_->setEnabled(false);
            liveButton_->setEnabled(false);
            sonyCaptureButton_->setEnabled(false);
            destinationButton_->setEnabled(false);
            for (auto *control : propertyControls_) control->setEnabled(false);
            status_->setText(tr("Closing · waiting for Sony SDK"));
            log(tr("Closing: waiting for Sony SDK disconnection and cleanup. The diagnostic log remains available."));
            simulator_->disconnectCamera();
            static_cast<SonyCamera *>(sony_)->beginShutdown();
            // An SDK call itself can block the worker, preventing its timer
            // from firing. Do not force-release its callback or device handle.
            QTimer::singleShot(12000, this, [this] { finishSonyShutdown(false); });
        }
        return;
    }
#endif
    simulator_->disconnectCamera();
    saveWindow();
    QMainWindow::closeEvent(event);
}

void MainWindow::log(const QString &message)
{
    const auto line = QDateTime::currentDateTime().toString(Qt::ISODate) + QStringLiteral("  ") + message;
    logView_->appendPlainText(line);
    QFile file(dataDirectory() + QStringLiteral("/astrosony.log"));
    if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        file.write(line.toUtf8());
        file.write("\n");
    }
}

void MainWindow::restoreWindow()
{
    QFile file(dataDirectory() + QStringLiteral("/settings.json"));
    if (!file.open(QIODevice::ReadOnly)) return;
    const auto object = QJsonDocument::fromJson(file.readAll()).object();
    restoreGeometry(QByteArray::fromBase64(object.value(QStringLiteral("windowGeometry")).toString().toLatin1()));
    const QString directory = object.value(QStringLiteral("saveDirectory")).toString();
    if (!directory.isEmpty() && QFileInfo(directory).isDir()) {
        saveDirectory_ = directory;
        destinationLabel_->setText(QDir::toNativeSeparators(directory));
        destinationLabel_->setToolTip(QDir::toNativeSeparators(directory));
    }
}

void MainWindow::saveWindow()
{
    QSaveFile file(dataDirectory() + QStringLiteral("/settings.json"));
    if (!file.open(QIODevice::WriteOnly)) return;
    const QJsonObject object{{QStringLiteral("windowGeometry"), QString::fromLatin1(saveGeometry().toBase64())},
                             {QStringLiteral("saveDirectory"), saveDirectory_}};
    file.write(QJsonDocument(object).toJson());
    file.commit();
}
