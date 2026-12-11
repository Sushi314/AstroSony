#include "mainwindow.h"
#include "core/simulatedcamera.h"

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

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), camera_(new SimulatedCamera(this)), propertiesLayout_(new QFormLayout),
      cameras_(new QComboBox), connectionButton_(new QPushButton(tr("Connect"))),
      captureButton_(new QPushButton(tr("Capture simulated frame"))), cancelButton_(new QPushButton(tr("Cancel"))),
      duration_(new QSpinBox), status_(label(tr("Disconnected"), "muted")),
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
    cameras_->setToolTip(tr("Only the simulated camera is available in this foundation."));
    top->addWidget(cameras_);
    top->addWidget(connectionButton_);
    top->addWidget(status_);
    top->addStretch();
    top->addWidget(label(tr("SIMULATION"), "simulation"));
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
    auto *description = label(tr("Simulated camera controls"), "muted");
    side->addWidget(description);
    propertiesLayout_->setContentsMargins(0, 4, 0, 4);
    propertiesLayout_->setHorizontalSpacing(14);
    propertiesLayout_->setVerticalSpacing(10);
    propertiesLayout_->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    side->addLayout(propertiesLayout_);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QStringLiteral("color: #292c31;"));
    side->addWidget(line);
    side->addWidget(label(tr("EXPOSURE"), "section"));
    duration_->setRange(1, 86400000);
    duration_->setValue(1000);
    duration_->setSuffix(tr(" ms"));
    duration_->setToolTip(tr("Duration of the simulated exposure in milliseconds."));
    auto *exposureLayout = new QFormLayout;
    exposureLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    exposureLayout->addRow(tr("Duration"), duration_);
    side->addLayout(exposureLayout);
    captureButton_->setObjectName(QStringLiteral("primary"));
    side->addWidget(captureButton_);
    side->addWidget(cancelButton_);
    progress_->setRange(0, 1000);
    progress_->setValue(0);
    progress_->setTextVisible(false);
    progress_->setFixedHeight(4);
    side->addWidget(progressText_);
    side->addWidget(progress_);
    side->addStretch();
    auto *note = label(tr("Synthetic preview only · No files saved"), "muted");
    note->setWordWrap(true);
    side->addWidget(note);
    body->addWidget(sidebar);
    root->addLayout(body, 1);
    setCentralWidget(central);
    statusBar()->addWidget(label(tr("SIMULATOR"), "simulation"));
    statusBar()->addWidget(label(tr("No physical camera connected"), "muted"));

    auto *dialog = new QDialog(this);
    dialog->setWindowTitle(tr("Diagnostic log"));
    dialog->resize(700, 420);
    auto *dialogLayout = new QVBoxLayout(dialog);
    logView_->setReadOnly(true);
    dialogLayout->addWidget(logView_);
    connect(logButton, &QPushButton::clicked, dialog, &QDialog::show);
    connect(connectionButton_, &QPushButton::clicked, this, [this] {
        if (connected_) camera_->disconnectCamera();
        else if (cameras_->currentIndex() >= 0) camera_->connectCamera(cameras_->currentData().toString());
    });
    connect(captureButton_, &QPushButton::clicked, this, [this] { camera_->capture(duration_->value()); });
    connect(cancelButton_, &QPushButton::clicked, camera_, &CameraBackend::cancelCapture);
    connect(camera_, &CameraBackend::camerasDiscovered, this, [this](const QList<CameraInfo> &devices) {
        cameras_->clear();
        for (const auto &device : devices) cameras_->addItem(device.name, device.id);
        connectionButton_->setEnabled(!devices.isEmpty());
        log(tr("Discovered %1 simulated camera(s).").arg(devices.size()));
    });
    connect(camera_, &CameraBackend::connectionChanged, this, [this](bool connected) {
        connected_ = connected;
        status_->setText(connected ? tr("Connected · simulated") : tr("Disconnected"));
        if (image_.isNull())
            viewer_->setText(connected ? tr("Capture a simulated frame to preview it here")
                                       : tr("Connect the simulated camera to begin"));
        connectionButton_->setText(connected ? tr("Disconnect") : tr("Connect"));
        cameras_->setEnabled(!connected);
        captureButton_->setEnabled(connected && !capturing_);
        duration_->setEnabled(connected && !capturing_);
        log(connected ? tr("Simulated camera connected.") : tr("Simulated camera disconnected."));
    });
    connect(camera_, &CameraBackend::propertiesChanged, this, &MainWindow::updateProperties);
    connect(camera_, &CameraBackend::captureStarted, this, [this](int duration) {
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
        log(tr("Simulated exposure started (%1 ms).").arg(duration));
    });
    const auto finish = [this] {
        capturing_ = false;
        progressTimer_->stop();
        captureButton_->setEnabled(connected_);
        duration_->setEnabled(connected_);
        cancelButton_->setEnabled(false);
        for (auto *control : propertyControls_) control->setEnabled(connected_);
    };
    connect(camera_, &CameraBackend::captureFinished, this, [this, finish](const QByteArray &data) {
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
    connect(camera_, &CameraBackend::captureCancelled, this, [this, finish] {
        finish();
        progress_->setValue(0);
        progressText_->setText(tr("Exposure cancelled"));
        log(tr("Simulated exposure cancelled."));
    });
    connect(camera_, &CameraBackend::errorOccurred, this, [this](const QString &message) {
        statusBar()->showMessage(message, 8000);
        log(tr("Error: %1").arg(message));
    });
    connect(progressTimer_, &QTimer::timeout, this, [this] {
        const auto elapsed = captureTimer_.elapsed();
        progress_->setValue(static_cast<int>(std::min<qint64>(1000, elapsed * 1000 / captureDurationMs_)));
    });
    captureButton_->setEnabled(false);
    cancelButton_->setEnabled(false);
    duration_->setEnabled(false);
    restoreWindow();
    log(tr("AstroSony started in simulation mode."));
    camera_->discover();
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
            auto *control = new QComboBox;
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
    camera_->disconnectCamera();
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
