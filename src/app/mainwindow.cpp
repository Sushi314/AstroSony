#include "mainwindow.h"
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

QString dataDirectory()
{
    const auto path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(path);
    return path;
}
}

MainWindow::MainWindow(QWidget *parent, bool enableSony)
    : QMainWindow(parent), camera_(nullptr), simulator_(new SimulatedCamera(this)), sony_(nullptr),
      propertiesLayout_(new QFormLayout),
      cameras_(new CameraComboBox), connectionButton_(new QPushButton(tr("Connect"))),
      refreshButton_(new QPushButton(tr("Refresh"))),
      captureButton_(new QPushButton(tr("Capture simulated frame"))), cancelButton_(new QPushButton(tr("Cancel"))),
      duration_(new QSpinBox), simulatorExposure_(new QWidget), status_(label(tr("Disconnected"), "muted")),
      backendLabel_(label(tr("SIMULATION"), "simulation")), description_(label(tr("Simulated camera controls"), "muted")),
      note_(label(tr("Synthetic preview only · No files saved"), "muted")),
      statusKind_(label(tr("SIMULATOR"), "simulation")), statusDetail_(label(tr("No physical camera connected"), "muted")),
      viewerTitle_(label(tr("IMAGE VIEWER"), "viewerTitle")), viewer_(label(tr("Connect the simulated camera to begin"), "viewerHint")),
      progressText_(label(tr("Ready"), "muted")), progress_(new QProgressBar),
      logView_(new QPlainTextEdit), progressTimer_(new QTimer(this))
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
    viewerLayout->addWidget(viewerTitle_);
    viewer_->setAlignment(Qt::AlignCenter);
    viewer_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    viewerLayout->addWidget(viewer_, 1);
    body->addWidget(viewerFrame, 1);

    auto *sidebar = new QFrame;
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setMinimumWidth(270);
    sidebar->setMaximumWidth(320);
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
    side->addStretch();
    note_->setWordWrap(true);
    side->addWidget(note_);
    body->addWidget(sidebar);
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
        if (shutdownRequested_ || !camera_ || connectionPending_) return;
        if (!connected_ && camera_ == sony_)
            log(tr("Connecting to Sony camera: %1.").arg(cameras_->currentText()));
        connectionPending_ = true;
        connectionButton_->setEnabled(false);
        cameras_->setEnabled(false);
        refreshButton_->setEnabled(false);
        status_->setText(connected_ ? tr("Disconnecting…") : tr("Connecting…"));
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
    attachBackend(simulator_, true);
#ifdef ASTROSONY_HAS_SONY_SDK
    if (enableSony) {
        auto *sony = new SonyCamera(this);
        sony_ = sony;
        attachBackend(sony_, false);
        connect(sony, &SonyCamera::shutdownFinished, this, [this] {
            shutdownFinished_ = true;
            log(tr("Sony SDK shutdown complete."));
            close();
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
                    status_->setText(connected_ ? tr("Connected · Sony") : tr("Disconnected"));
                }
            }
            if (shutdownRequested_) {
                status_->setText(tr("Closing · waiting for Sony SDK"));
                return;
            }
            connectionButton_->setEnabled(!busy && !connectionPending_ && camera_);
            cameras_->setEnabled(!busy && !connectionPending_ && !connected_);
            refreshButton_->setEnabled(!busy && !connectionPending_ && !connected_);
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
    if (shutdownRequested_ || connected_ || connectionPending_ || sonyDiscoveryPending_) return;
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
        if (connected_ || connectionPending_) {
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
        if (simulated) connectionPending_ = false;
        status_->setText(shutdownRequested_ ? tr("Closing · waiting for Sony SDK")
                           : connected ? (simulated ? tr("Connected · simulated") : tr("Connected · Sony")) : tr("Disconnected"));
        connectionButton_->setText(connected ? tr("Disconnect") : tr("Connect"));
        connectionButton_->setEnabled(!shutdownRequested_ && !sonyBusy_ && !connectionPending_);
        cameras_->setEnabled(!shutdownRequested_ && !connected && !sonyBusy_ && !connectionPending_);
        refreshButton_->setEnabled(!shutdownRequested_ && !connected && !sonyBusy_ && !connectionPending_);
        captureButton_->setEnabled(!shutdownRequested_ && simulated && connected && !capturing_);
        duration_->setEnabled(!shutdownRequested_ && simulated && connected && !capturing_);
        if (!connected) updateProperties({});
        if (image_.isNull()) viewer_->setText(connected && simulated ? tr("Capture a simulated frame to preview it here")
                                                    : connected ? tr("Sony camera connected · Live view is not yet available")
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
    if (shutdownRequested_ || connected_ || connectionPending_) return;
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
    connectionButton_->setEnabled(camera_ != nullptr && !sonyBusy_);
    backendLabel_->setText(simulated ? tr("SIMULATION") : tr("SONY USB"));
    statusKind_->setText(simulated ? tr("SIMULATOR") : tr("SONY USB"));
    statusDetail_->setText(simulated ? tr("No physical camera connected") : tr("Physical camera selected"));
    description_->setText(simulated ? tr("Simulated camera controls") : tr("Sony camera connection"));
    note_->setText(simulated ? tr("Synthetic preview only · No files saved")
                             : tr("Camera settings, live view and capture are not available yet."));
    viewer_->setText(simulated ? tr("Connect the simulated camera to begin") : tr("Connect the selected Sony camera to begin"));
    simulatorExposure_->setVisible(simulated);
}

void MainWindow::updateProperties(const QList<CameraProperty> &properties)
{
    QStringList schema;
    for (const auto &property : properties)
        schema.append(property.id + QChar(0x1f) + property.label + QChar(0x1f)
                      + (property.writable ? QLatin1String("w") : QLatin1String("r")));
    if (schema == propertySchema_) {
        for (const auto &property : properties) {
            if (auto *control = propertyControls_.value(property.id, nullptr)) {
                const QSignalBlocker blocker(control);
                QStringList existing;
                for (int i = 0; i < control->count(); ++i) existing.append(control->itemText(i));
                if (existing != property.choices) {
                    control->clear();
                    control->addItems(property.choices);
                }
                control->setCurrentText(property.value);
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
    propertySchema_ = schema;
    for (const auto &property : properties) {
        if (property.writable) {
            auto *control = new CameraComboBox;
            control->setObjectName(QStringLiteral("property_") + property.id);
            control->addItems(property.choices);
            control->setCurrentText(property.value);
            control->setEnabled(!capturing_);
            propertiesLayout_->addRow(property.label, control);
            propertyControls_.insert(property.id, control);
            connect(control, &QComboBox::currentTextChanged, this, [this, id = property.id](const QString &value) {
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
    if (!image_.isNull()) viewer_->setPixmap(image_.scaled(viewer_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    displayImage();
}

void MainWindow::closeEvent(QCloseEvent *event)
{
#ifdef ASTROSONY_HAS_SONY_SDK
    if (sony_ && !shutdownFinished_) {
        event->ignore();
        if (!shutdownRequested_) {
            shutdownRequested_ = true;
            connectionButton_->setEnabled(false);
            cameras_->setEnabled(false);
            refreshButton_->setEnabled(false);
            captureButton_->setEnabled(false);
            cancelButton_->setEnabled(false);
            duration_->setEnabled(false);
            for (auto *control : propertyControls_) control->setEnabled(false);
            status_->setText(tr("Closing · waiting for Sony SDK"));
            log(tr("Closing: waiting for Sony SDK disconnection and cleanup. The diagnostic log remains available."));
            simulator_->disconnectCamera();
            static_cast<SonyCamera *>(sony_)->beginShutdown();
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
}

void MainWindow::saveWindow()
{
    QSaveFile file(dataDirectory() + QStringLiteral("/settings.json"));
    if (!file.open(QIODevice::WriteOnly)) return;
    const QJsonObject object{{QStringLiteral("windowGeometry"), QString::fromLatin1(saveGeometry().toBase64())}};
    file.write(QJsonDocument(object).toJson());
    file.commit();
}
