#include "mainwindow.h"
#include "togglegeometry.h"
#include "imageviewer.h"
#include "inspectioncontrols.h"
#include "core/capturesequence.h"
#include "core/focuspeaking.h"
#include "core/imagepreview.h"
#include "core/simulatedcamera.h"
#ifdef ASTROSONY_HAS_SONY_SDK
#include "core/sonycamera.h"
#endif

#include <QCloseEvent>
#include <QCheckBox>
#include <QComboBox>
#include <QAbstractButton>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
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
#include <QListWidget>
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
#include <QWheelEvent>

#include <algorithm>
#include <functional>

using namespace AstroSony;

namespace {
// Shared compact controls. Selection is updated explicitly so camera-backed
// switches display readback, rather than optimistically displaying a request.
class SegmentedSwitch final : public QWidget {
public:
    SegmentedSwitch(const QString &first, const QString &second, QWidget *parent = nullptr) : QWidget(parent) {
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        auto *buttons = new QHBoxLayout;
        buttons->setSpacing(2);
        for (int i = 0; i != 2; ++i) {
            auto *button = new QPushButton(i == 0 ? first : second);
            button->setObjectName(i == 0 ? QStringLiteral("firstSegment") : QStringLiteral("secondSegment"));
            button->setCheckable(true);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            button->setStyleSheet(QStringLiteral("QPushButton { min-height: 24px; padding: 0 5px; border-radius: 4px; }"));
            buttons->addWidget(button);
            buttons_[i] = button;
            connect(button, &QPushButton::clicked, this, [this, i] {
                setCurrentIndex(current_);
                if (requested) requested(i);
            });
        }
        layout->addLayout(buttons);
        actual_ = new QLabel;
        actual_->setObjectName(QStringLiteral("muted"));
        actual_->setWordWrap(true);
        actual_->hide();
        layout->addWidget(actual_);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    }
    int currentIndex() const { return current_; }
    void setCurrentIndex(int index) {
        current_ = index;
        for (int i = 0; i != 2; ++i) buttons_[i]->setChecked(i == index);
    }
    void setChoiceEnabled(int index, bool enabled) { buttons_[index]->setEnabled(enabled); }
    void setActualText(const QString &actual) {
        actual_->setText(actual.isEmpty() ? QString() : tr("Actual: %1").arg(actual));
        actual_->setVisible(!actual.isEmpty());
    }
    std::function<void(int)> requested;
private:
    QPushButton *buttons_[2]{};
    QLabel *actual_ = nullptr;
    int current_ = -1;
};

class CompactToggle final : public QPushButton {
public:
    explicit CompactToggle(const QString &name) : QPushButton() {
        setAccessibleName(name);
        setCheckable(true);
        setFixedSize(38, 22);
        setCursor(Qt::PointingHandCursor);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor track = !isEnabled() ? QColor("#25282d") : isChecked() ? QColor("#416e99") : QColor("#30343a");
        painter.setPen(hasFocus() ? QColor("#83b1dd") : QColor("#474c54"));
        painter.setBrush(track);
        const auto geometry = AstroSony::toggleGeometry(size(), isChecked());
        painter.drawRoundedRect(geometry.track, geometry.track.height() / 2, geometry.track.height() / 2);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isEnabled() ? QColor("#e0e7ef") : QColor("#666b73"));
        painter.drawEllipse(geometry.thumb);
    }
};

// Draw a small, high-contrast indicator consistently on all desktop platforms.
class CameraComboBox final : public QComboBox {
public:
    explicit CameraComboBox(QWidget *parent = nullptr) : QComboBox(parent) {
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(5);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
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

class ElidedLabel final : public QLabel {
public:
    explicit ElidedLabel(const QString &value) { setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred); setFullText(value); }
    void setFullText(const QString &value) { full_ = value; setToolTip(value); updateText(); }
    QSize sizeHint() const override { auto size = QLabel::sizeHint(); size.setWidth(0); return size; }
    QSize minimumSizeHint() const override { auto size = QLabel::minimumSizeHint(); size.setWidth(0); return size; }
protected:
    void resizeEvent(QResizeEvent *event) override { QLabel::resizeEvent(event); updateText(); }
private:
    void updateText() { QLabel::setText(fontMetrics().elidedText(full_, Qt::ElideMiddle, qMax(0, contentsRect().width()))); }
    QString full_;
};

// Preserve the complete status text while making constrained toolbars legible.
class ToolbarLabel final : public QLabel {
public:
    explicit ToolbarLabel(const QString &value, const char *style) : QLabel(value) {
        setObjectName(QString::fromLatin1(style));
        setMinimumWidth(0);
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.setPen(palette().color(foregroundRole()));
        painter.setFont(font());
        painter.drawText(contentsRect(), alignment() | Qt::TextSingleLine,
                         fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width()));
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
    control->setToolTip(property.value);
    control->setEnabled(enabled && currentIsChoice);
}

void refreshPropertySegment(SegmentedSwitch *control, const CameraProperty &property, bool enabled)
{
    const QString first = property.id == QLatin1String("focus") ? QStringLiteral("MF") : QStringLiteral("RAW");
    const QString second = property.id == QLatin1String("focus") ? QStringLiteral("AF-C") : QStringLiteral("JPEG");
    const int selected = property.value == first ? 0 : property.value == second ? 1 : -1;
    control->setCurrentIndex(selected);
    control->setActualText(selected < 0 ? property.value : QString());
    control->setToolTip(selected < 0 ? QObject::tr("Camera reports: %1").arg(property.value) : QString());
    control->setChoiceEnabled(0, property.writable && property.choices.contains(first));
    control->setChoiceEnabled(1, property.writable && property.choices.contains(second));
    control->setEnabled(enabled);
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
      liveButton_(new CompactToggle(tr("Live view"))), sonyCaptureButton_(new QPushButton(tr("Capture image"))),
      destinationButton_(new QPushButton(tr("Choose save folder"))),
      sequenceStopButton_(new QPushButton(tr("Stop"))), latestButton_(new QPushButton(tr("Latest image"))),
      duration_(new QSpinBox), bulbDuration_(new QSpinBox), frameCount_(new QSpinBox), interval_(new QSpinBox),
      captureMode_(new SegmentedSwitch(tr("Single"), tr("Sequence"))), frameType_(new CameraComboBox), storageDestination_(new CameraComboBox), sonyAcquisitionLayout_(new QFormLayout),
      simulatorExposure_(new QWidget), sonyControls_(new QWidget), status_(new ToolbarLabel(tr("Disconnected"), "muted")),
      backendLabel_(label(tr("SIMULATION"), "simulation")), description_(label(tr("Simulated camera controls"), "muted")),
      note_(label(tr("Synthetic preview only · No files saved"), "muted")),
      destinationLabel_(new ElidedLabel(tr("No save folder selected"))),
      sequenceStatus_(label(tr("Ready"), "muted")),
      statusKind_(label(tr("SIMULATOR"), "simulation")), statusDetail_(label(tr("No physical camera connected"), "muted")),
      viewerTitle_(new ToolbarLabel(tr("IMAGE VIEWER"), "viewerTitle")), viewer_(new ImageViewer),
      progressText_(label(tr("Ready"), "muted")), progress_(new QProgressBar),
      logView_(new QPlainTextEdit), progressTimer_(new QTimer(this)),
      sequence_(new CaptureSequence(this)), imagePreview_(new ImagePreview(this)),
      historyPreview_(new ImagePreview(this)), inspection_(new InspectionControls),
      focusPeaking_(new FocusPeaking(this)), peakingButton_(new CompactToggle(tr("Focus peaking"))),
      historyList_(new QListWidget)
{
    setWindowTitle(tr("AstroSony"));
    resize(1280, 800);
    setMinimumSize(600, 340);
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
    destinationLabel_->setObjectName(QStringLiteral("captureDestination"));

    auto *central = new QWidget;
    auto *root = new QVBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto *toolbar = new QFrame;
    toolbar->setObjectName(QStringLiteral("toolbar"));
    auto *top = new QHBoxLayout(toolbar);
    top->setContentsMargins(12, 8, 12, 8);
    top->setSpacing(8);
    top->addWidget(label(QStringLiteral("ASTROSONY"), "brand"));
    cameras_->setMinimumWidth(125);
    cameras_->setMaximumWidth(220);
    cameras_->setMinimumContentsLength(16);
    cameras_->setToolTip(tr("Select a discovered camera or the explicitly labeled simulator."));
    top->addWidget(cameras_);
    top->addWidget(refreshButton_);
    top->addWidget(connectionButton_);
    status_->setMinimumWidth(0);
    status_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    top->addWidget(status_, 1);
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
    viewerLayout->setContentsMargins(12, 12, 12, 12);
    auto *viewerTools = new QHBoxLayout;
    viewerTitle_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    viewerTitle_->setMinimumWidth(30);
    viewerTools->addWidget(viewerTitle_);
    latestButton_->setEnabled(false);
    viewerTools->addWidget(latestButton_);
    auto *scale = new CameraComboBox;
    scale->setObjectName(QStringLiteral("imageScale"));
    scale->setFixedWidth(82);
    for (const int percent : {50, 75, 100, 150, 200, 300, 400, 600, 800})
        scale->addItem(tr("%1%").arg(percent), percent);
    scale->setCurrentIndex(scale->findData(100));
    scale->setToolTip(tr("Image scale relative to the automatically fitted image."));
    viewerTools->addWidget(label(tr("Image scale"), "muted"));
    viewerTools->addWidget(scale);
    auto *crosshair = new CompactToggle(tr("Crosshair"));
    crosshair->setObjectName(QStringLiteral("crosshairButton"));
    viewerTools->addWidget(label(tr("Crosshair"), "muted"));
    viewerTools->addWidget(crosshair);
    viewerLayout->addLayout(viewerTools);
    connect(scale, &QComboBox::currentIndexChanged, this, [this, scale] { viewer_->setScalePercent(scale->currentData().toInt()); });
    connect(crosshair, &QPushButton::toggled, viewer_, &ImageViewer::setCrosshairVisible);
    viewer_->setAlignment(Qt::AlignCenter);
    viewer_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    viewerLayout->addWidget(viewer_, 1);
    auto *historyButton = new QPushButton(tr("Recent captures ▸"));
    historyButton->setCheckable(true);
    historyButton->setToolTip(tr("Show or hide recent captures from this session."));
    viewerLayout->addWidget(historyButton, 0, Qt::AlignLeft);
    historyList_->setFlow(QListView::LeftToRight);
    historyList_->setWrapping(false);
    historyList_->setResizeMode(QListView::Adjust);
    historyList_->setViewMode(QListView::IconMode);
    historyList_->setIconSize(QSize(96, 60));
    historyList_->setFixedHeight(100);
    historyList_->setVisible(false);
    viewerLayout->addWidget(historyList_);
    connect(historyButton, &QPushButton::toggled, this, [this, historyButton](bool shown) {
        historyButton->setText(shown ? tr("Recent captures ▾") : tr("Recent captures ▸"));
        historyList_->setVisible(shown);
    });
    body->addWidget(viewerFrame, 1);

    auto *sidebar = new QFrame;
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setMinimumWidth(0);
    auto *side = new QVBoxLayout(sidebar);
    side->setContentsMargins(14, 16, 14, 14);
    side->setSpacing(8);
    side->addWidget(label(tr("CAMERA"), "section"));
    side->addWidget(description_);
    propertiesLayout_->setContentsMargins(0, 4, 0, 4);
    propertiesLayout_->setHorizontalSpacing(8);
    propertiesLayout_->setVerticalSpacing(7);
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
    auto *viewingLayout = new QFormLayout;
    viewingLayout->setContentsMargins(0, 0, 0, 0);
    viewingLayout->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    liveButton_->setObjectName(QStringLiteral("liveViewToggle"));
    viewingLayout->addRow(tr("Live view"), liveButton_);
    peakingButton_->setObjectName(QStringLiteral("focusPeakingButton"));
    peakingButton_->setEnabled(false);
    peakingButton_->setToolTip(tr("Highlight sharp edges in live view; software overlay only."));
    viewingLayout->addRow(tr("Focus peaking"), peakingButton_);
    sonyLayout->addLayout(viewingLayout);
    auto *storageLayout = new QFormLayout;
    storageLayout->setContentsMargins(0, 0, 0, 0);
    storageLayout->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    storageDestination_->setObjectName(QStringLiteral("storageDestination"));
    storageDestination_->addItem(tr("Unavailable"));
    storageDestination_->setEnabled(false);
    storageLayout->addRow(tr("Save to"), storageDestination_);
    sonyLayout->addLayout(storageLayout);
    connect(storageDestination_, &QComboBox::currentTextChanged, this, [this](const QString &value) {
        if (!camera_ || !connected_ || !destinationSelectable_ || value == confirmedDestination_ ||
            sonyCapturePending_ || sequence_->active()) return;
        const QSignalBlocker blocker(storageDestination_);
        storageDestination_->setCurrentText(confirmedDestination_);
        camera_->setProperty(QStringLiteral("storageDestination"), value);
    });
    connect(peakingButton_, &QPushButton::toggled, this, [this](bool enabled) {
        peakingEnabled_ = enabled;
        if (!enabled) { focusPeaking_->cancel(); viewer_->clearPeakingOverlay(); }
    });
    connect(focusPeaking_, &FocusPeaking::ready, this, [this](const QImage &frame, const QImage &overlay) {
        if (!peakingEnabled_ || !sonyLiveRequested_ || !connected_ || camera_ != sony_) return;
        image_ = QPixmap::fromImage(frame);
        displayImage();
        viewer_->setPeakingOverlay(overlay);
    });
    sonyLayout->addWidget(destinationButton_);
    sonyLayout->addWidget(destinationLabel_);
    captureMode_->setObjectName(QStringLiteral("captureMode"));
    static_cast<SegmentedSwitch *>(captureMode_)->setCurrentIndex(0);
    frameType_->setObjectName(QStringLiteral("frameType"));
    const auto addFrameType = [this](const QString &name, CaptureFrameType type, const QString &tip) {
        frameType_->addItem(name, int(type));
        frameType_->setItemData(frameType_->count() - 1, tip, Qt::ToolTipRole);
    };
    addFrameType(tr("Light"), CaptureFrameType::Light,
                 tr("Main image of your target. Frame and focus, then take about 10–50 exposures."));
    addFrameType(tr("Dark"), CaptureFrameType::Dark,
                 tr("Measures sensor noise. Cover the scope; match light exposure, ISO and temperature. Take about 10–20."));
    addFrameType(tr("Flat"), CaptureFrameType::Flat,
                 tr("Corrects uneven illumination and vignetting. Keep the same focus and optical setup; point at an evenly lit surface. Take about 10–20."));
    addFrameType(tr("Bias"), CaptureFrameType::Bias,
                 tr("Measures camera read noise. Cover the scope and use the fastest shutter speed at the same ISO. Take about 20–50."));
    addFrameType(tr("Dark flat"), CaptureFrameType::DarkFlat,
                 tr("Calibrates flats. Cover the scope and match the flat exposure and ISO. Take about 10–20."));
    addFrameType(tr("Test Image"), CaptureFrameType::TestImage,
                 tr("Checks framing, focus and exposure before your main images. Take a short test exposure."));
    connect(frameType_, &QComboBox::currentIndexChanged, this, [this](int index) {
        frameType_->setToolTip(frameType_->itemData(index, Qt::ToolTipRole).toString());
    });
    frameType_->setToolTip(frameType_->itemData(frameType_->currentIndex(), Qt::ToolTipRole).toString());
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
    static_cast<SegmentedSwitch *>(captureMode_)->requested = [this](int index) {
        static_cast<SegmentedSwitch *>(captureMode_)->setCurrentIndex(index);
        sonyAcquisitionLayout_->setRowVisible(frameCount_, index == 1);
        sonyAcquisitionLayout_->setRowVisible(interval_, index == 1);
        sonyCaptureButton_->setText(index == 1 ? tr("Start sequence") : tr("Capture image"));
    };
    side->addWidget(sonyControls_);
    side->addWidget(inspection_);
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
    qApp->installEventFilter(this);
    root->addLayout(body, 1);
    setCentralWidget(central);
    statusBar()->addWidget(statusKind_);
    statusBar()->addWidget(statusDetail_);

    auto *dialog = new QDialog(this);
    dialog->setWindowTitle(tr("Diagnostic log"));
    dialog->resize(700, 420);
    auto *dialogLayout = new QVBoxLayout(dialog);
    auto *verboseDiagnostics = new QCheckBox(tr("Verbose SDK diagnostics"));
    verboseDiagnostics->setToolTip(tr("Include routine SDK property notifications and successful property reads in the log."));
    dialogLayout->addWidget(verboseDiagnostics);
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
        const QPixmap loaded = QPixmap::fromImage(preview);
        if (path == latestPath_) latestImage_ = loaded;
        latestButton_->setEnabled(!latestPath_.isEmpty());
        if (!sonyLiveRequested_ && camera_ == sony_) {
            image_ = loaded;
            viewerTitle_->setText(tr("CAPTURE PREVIEW · %1").arg(QFileInfo(path).fileName()));
            displayImage();
        }
    });
    connect(imagePreview_, &ImagePreview::failed, this, [this](const QString &path, const QString &reason) {
        if (path == latestPath_) latestImage_ = QPixmap();
        log(tr("Preview unavailable for %1: %2").arg(path, reason));
        if (!sonyLiveRequested_ && camera_ == sony_) {
            image_ = QPixmap();
            viewer_->setText(tr("Captured file saved; preview unavailable"));
        }
    });
    connect(latestButton_, &QPushButton::clicked, this, [this] {
        if (latestPath_.isEmpty()) return;
        inspection_->cancel();
        peakingButton_->setChecked(false);
        peakingButton_->setEnabled(false);
#ifdef ASTROSONY_HAS_SONY_SDK
        if (sony_ && sonyLiveRequested_) static_cast<SonyCamera *>(sony_)->stopLiveView();
#endif
        sonyLiveRequested_ = false;
        sonyLiveConfirmed_ = false;
        ++sonyLiveGeneration_;
        inspectingHistory_ = false;
        liveButton_->setChecked(false);
        if (latestImage_.isNull()) {
            imagePreview_->load(latestPath_);
            return;
        }
        image_ = latestImage_;
        viewerTitle_->setText(tr("LATEST CAPTURE · %1").arg(QFileInfo(latestPath_).fileName()));
        displayImage();
    });
    const auto nextThumbnail = [this] {
        if (historyLoading_ || historyQueue_.isEmpty()) return;
        historyLoading_ = true;
        historyPreview_->load(historyQueue_.takeFirst());
    };
    connect(historyPreview_, &ImagePreview::ready, this, [this, nextThumbnail](const QImage &thumbnail, const QString &path) {
        for (int i = 0; i < historyList_->count(); ++i) {
            auto *item = historyList_->item(i);
            if (item->data(Qt::UserRole).toString() == path) {
                item->setIcon(QPixmap::fromImage(thumbnail.scaled(96, 60, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
                break;
            }
        }
        historyLoading_ = false;
        nextThumbnail();
    });
    connect(historyPreview_, &ImagePreview::failed, this, [this, nextThumbnail](const QString &, const QString &) {
        historyLoading_ = false;
        nextThumbnail();
    });
    connect(historyList_, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        const auto path = item->data(Qt::UserRole).toString();
        if (path.isEmpty()) return;
        inspection_->cancel();
        peakingButton_->setChecked(false);
        peakingButton_->setEnabled(false);
#ifdef ASTROSONY_HAS_SONY_SDK
        if (sony_ && sonyLiveRequested_) static_cast<SonyCamera *>(sony_)->stopLiveView();
#endif
        sonyLiveRequested_ = false;
        sonyLiveConfirmed_ = false;
        ++sonyLiveGeneration_;
        liveButton_->setChecked(false);
        inspectingHistory_ = true;
        imagePreview_->load(path);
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
            static_cast<ElidedLabel *>(destinationLabel_)->setFullText(QDir::toNativeSeparators(directory));
            sonyCaptureButton_->setEnabled(sonyCaptureReady());
        });
        connect(liveButton_, &QPushButton::clicked, this, [this, sony] {
            if (!connected_ || camera_ != sony_) { liveButton_->setChecked(sonyLiveConfirmed_); return; }
            sonyLiveRequested_ = !sonyLiveRequested_;
            sonyLiveConfirmed_ = false;
            liveButton_->setChecked(false);
            ++sonyLiveGeneration_;
            inspection_->cancel();
            if (!sonyLiveRequested_) peakingButton_->setChecked(false);
            peakingButton_->setEnabled(false);
            liveInspectionTimer_.invalidate();
            if (sonyLiveRequested_) {
                viewerTitle_->setText(tr("LIVE VIEW"));
                viewer_->setText(tr("Waiting for live view…"));
                liveButton_->setToolTip(tr("Waiting for the camera. Click to cancel."));
                sony->startLiveView();
                armSonyLiveViewTimeout();
            } else {
                liveButton_->setToolTip(QString());
                sony->stopLiveView();
                if (!latestImage_.isNull()) {
                    image_ = latestImage_;
                    viewerTitle_->setText(tr("LATEST CAPTURE · %1").arg(QFileInfo(latestPath_).fileName()));
                    displayImage();
                }
            }
        });
        connect(sonyCaptureButton_, &QPushButton::clicked, this, [this] {
            if (!sonyCaptureReady()) return;
            const int frames = static_cast<SegmentedSwitch *>(captureMode_)->currentIndex() == 1 ? frameCount_->value() : 1;
            const qint64 exposure = shutterDurationMs(confirmedPropertyValues_.value(QStringLiteral("shutter")), bulbDuration_->value());
            sequenceExposureMs_ = exposure;
            sequenceFrameType_ = static_cast<CaptureFrameType>(frameType_->currentData().toInt());
            log(tr("Starting %1 capture(s), frame type %2.").arg(frames).arg(frameType_->currentText()));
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
                storageDestination_->setEnabled(false);
                for (auto *control : propertyControls_) control->setEnabled(false);
                for (auto *control : segmentedPropertyControls_) control->setEnabled(false);
            }
        });
        connect(sequenceStopButton_, &QPushButton::clicked, sequence_, &CaptureSequence::stop);
        connect(sequence_, &CaptureSequence::captureRequested, this, [this, sony] {
            if (!connected_ || camera_ != sony_) { sequence_->interrupted(); return; }
            liveButton_->setEnabled(false);
            sony->captureToDirectory(saveDirectory_, bulbDuration_->value(), sequenceFrameType_);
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
            sonyCaptureButton_->setEnabled(sonyCaptureReady());
            captureMode_->setEnabled(!shutdownRequested_);
            frameType_->setEnabled(!shutdownRequested_);
            frameCount_->setEnabled(!shutdownRequested_);
            interval_->setEnabled(!shutdownRequested_);
            bulbDuration_->setEnabled(!shutdownRequested_);
            destinationButton_->setEnabled(!shutdownRequested_);
            storageDestination_->setEnabled(!shutdownRequested_ && connected_ && destinationSelectable_);
            for (auto it = propertyControls_.cbegin(); it != propertyControls_.cend(); ++it)
                it.value()->setEnabled(!shutdownRequested_ && connected_ && propertySelectable_.value(it.key()));
            for (auto it = segmentedPropertyControls_.cbegin(); it != segmentedPropertyControls_.cend(); ++it)
                it.value()->setEnabled(!shutdownRequested_ && connected_ && propertySelectable_.value(it.key()));
            sequenceStatus_->setText(reason);
            log(reason);
        });
        connect(sony, &SonyCamera::liveViewFrame, this, [this, sony](const QImage &frame) {
            if (!shutdownRequested_ && camera_ == sony_ && connected_ && sonyLiveRequested_) {
                if (!sonyLiveConfirmed_) {
                    sonyLiveConfirmed_ = true;
                    liveButton_->setChecked(true);
                    liveButton_->setToolTip(QString());
                    peakingButton_->setEnabled(true);
                }
                viewerTitle_->setText(tr("LIVE VIEW"));
                if (peakingEnabled_) focusPeaking_->request(frame);
                else { image_ = QPixmap::fromImage(frame); displayImage(); }
            }
            sony->acknowledgeLiveViewFrame();
        });
        connect(sony, &SonyCamera::fileTransferred, this, [this](const QString &path) {
            log(tr("Camera file transferred: %1").arg(path));
            statusBar()->showMessage(tr("Camera file saved: %1").arg(QFileInfo(path).fileName()), 8000);
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QLatin1String("arw") || suffix == QLatin1String("jpg") || suffix == QLatin1String("jpeg")) {
                latestPath_ = path;
                latestImage_ = QPixmap();
                latestButton_->setEnabled(true);
                auto *item = new QListWidgetItem(QFileInfo(path).fileName(), historyList_);
                item->setData(Qt::UserRole, path);
                item->setToolTip(path);
                while (historyList_->count() > 20) delete historyList_->takeItem(0);
                historyQueue_.append(path);
                while (historyQueue_.size() > 20) historyQueue_.removeFirst();
                if (!historyLoading_) {
                    historyLoading_ = true;
                    historyPreview_->load(historyQueue_.takeFirst());
                }
                if (!inspectingHistory_) imagePreview_->load(path);
            }
        });
        connect(sony, &SonyCamera::captureStateChanged, this, [this](bool pending, const QString &message) {
            sonyCapturePending_ = pending;
            sonyCaptureButton_->setEnabled(sonyCaptureReady());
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
            if (!active && sonyCancelPending_ && !connected_) {
                sonyLiveRequested_ = false;
                ++sonyLiveGeneration_;
            }
            if (!active) sonyCancelPending_ = false;
            updateConnectionControls();
        });
        connect(sony, &SonyCamera::statusChanged, this, [this](const QString &message) {
            if (!shutdownRequested_ && camera_ == sony_) status_->setText(message);
        });
        connect(sony, &SonyCamera::diagnosticMessage, this, [this, verboseDiagnostics](const QString &message) {
            // Suppress only explicitly identified routine successes. Errors,
            // stale callbacks, command results and state changes remain visible.
            const bool routineCallback = message.startsWith(QStringLiteral("Sony OnPropertyChanged: CrError_None"))
                                         && !message.contains(QStringLiteral("stale"));
            const bool routineRead = (message.startsWith(QStringLiteral("Sony GetDeviceProperties() returned CrError_None")) ||
                                      message.startsWith(QStringLiteral("Sony ReleaseDeviceProperties() returned CrError_None")));
            const bool routineSetting = message.startsWith(QStringLiteral("Long-exposure noise reduction property value:")) ||
                                        message.startsWith(QStringLiteral("BULB timer property absent; SDK 2.02 lists ILCE-7M4")) ||
                                        message.startsWith(QStringLiteral("BULB timer property value:"));
            if (verboseDiagnostics->isChecked() || !(routineCallback || routineRead || routineSetting)) log(message);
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
        if (!connected || simulated) {
            sonyLiveConfirmed_ = false;
            ++sonyLiveGeneration_;
            liveButton_->setChecked(false);
            liveButton_->setToolTip(QString());
            peakingButton_->setChecked(false);
            peakingButton_->setEnabled(false);
        } else {
            peakingButton_->setEnabled(sonyLiveConfirmed_);
            if (sonyLiveRequested_) {
                liveButton_->setToolTip(tr("Waiting for the camera. Click to cancel."));
                armSonyLiveViewTimeout();
            }
        }
        sonyCaptureButton_->setEnabled(sonyCaptureReady());
        if (!connected && !simulated && !sonyReconnecting_) {
            sonyLiveRequested_ = false;
            liveButton_->setChecked(false);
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
        for (auto it = pendingSegmentValues_.cbegin(); it != pendingSegmentValues_.cend(); ++it) {
            if (auto *control = segmentedPropertyControls_.value(it.key(), nullptr)) {
                control->setEnabled(connected_ && !shutdownRequested_ && !sequence_->active());
                control->setToolTip(tr("Camera setting was not confirmed. Check the camera or lens and try again."));
            }
        }
        pendingSegmentValues_.clear();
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
        inspection_->cancel();
        peakingButton_->setChecked(false);
        peakingButton_->setEnabled(false);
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

void MainWindow::armSonyLiveViewTimeout()
{
#ifdef ASTROSONY_HAS_SONY_SDK
    const quint64 generation = ++sonyLiveGeneration_;
    QTimer::singleShot(10000, this, [this, generation] {
        if (generation != sonyLiveGeneration_ || !sonyLiveRequested_ || sonyLiveConfirmed_ || !connected_ || camera_ != sony_) return;
        sonyLiveRequested_ = false;
        liveButton_->setChecked(false);
        liveButton_->setToolTip(QString());
        peakingButton_->setEnabled(false);
        static_cast<SonyCamera *>(sony_)->stopLiveView();
        const auto message = tr("No live-view frame received. Check the camera and try again.");
        viewer_->setText(message);
        statusBar()->showMessage(message, 10000);
        log(message);
    });
#endif
}

bool MainWindow::sonyCaptureReady() const
{
    return !shutdownRequested_ && camera_ == sony_ && connected_ && destinationKnown_ &&
           (confirmedDestination_ == QLatin1String("Camera only") || !saveDirectory_.isEmpty()) &&
           !sonyCapturePending_ && !sequence_->active();
}

void MainWindow::finishSonyShutdown(bool clean)
{
    if (!shutdownRequested_ || shutdownFinished_) return;
    shutdownFinished_ = true;
    log(clean ? tr("Sony SDK shutdown complete.")
              : tr("Sony SDK cleanup did not finish; remaining resources are retained until process exit."));
    close();
}

void MainWindow::updateProperties(const QList<CameraProperty> &allProperties)
{
    QList<CameraProperty> properties;
    bool foundDestination = false;
    for (const auto &property : allProperties) {
        if (property.id == QLatin1String("liveViewQuality") || property.id == QLatin1String("physicalStorageDestination")) continue;
        if (property.id != QLatin1String("storageDestination")) { properties.append(property); continue; }
        foundDestination = true;
        confirmedDestination_ = property.value;
        destinationKnown_ = confirmedDestination_ == QLatin1String("Computer only") ||
                            confirmedDestination_ == QLatin1String("Camera only") ||
                            confirmedDestination_ == QLatin1String("Computer + Camera");
        destinationSelectable_ = property.writable && property.choices.contains(property.value);
        const QSignalBlocker blocker(storageDestination_);
        refreshPropertyCombo(storageDestination_, property, connected_ && !shutdownRequested_ &&
                             !sonyCapturePending_ && !sequence_->active());
    }
    if (!foundDestination) {
        confirmedDestination_.clear();
        destinationKnown_ = destinationSelectable_ = false;
        const QSignalBlocker blocker(storageDestination_);
        storageDestination_->clear();
        storageDestination_->addItem(tr("Unavailable"));
        storageDestination_->setEnabled(false);
    }
    const bool showFolder = confirmedDestination_ != QLatin1String("Camera only");
    destinationButton_->setVisible(showFolder);
    destinationLabel_->setVisible(showFolder);
    if (!sequence_->active() && !sonyCapturePending_) {
        const auto cameraOnlyWarning = tr("Camera-only capture is unavailable: card recording cannot be confirmed.");
        const auto bothWarning = tr("Card recording cannot be confirmed; a sequence stops after one capture.");
        if (sequenceStatus_->text() == cameraOnlyWarning || sequenceStatus_->text() == bothWarning)
            sequenceStatus_->setText(tr("Ready"));
    }
    sonyCaptureButton_->setEnabled(sonyCaptureReady());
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
            const bool segmented = property.id == QLatin1String("focus") || property.id == QLatin1String("fileType");
            propertySelectable_.insert(property.id, property.writable && (segmented || property.choices.contains(property.value)));
            if (auto *control = segmentedPropertyControls_.value(property.id, nullptr)) {
                if (pendingSegmentValues_.value(property.id) == property.value) pendingSegmentValues_.remove(property.id);
                refreshPropertySegment(static_cast<SegmentedSwitch *>(control), property,
                                       !capturing_ && !shutdownRequested_ && !sequence_->active() &&
                                       !pendingSegmentValues_.contains(property.id));
                if (pendingSegmentValues_.contains(property.id)) control->setToolTip(tr("Waiting for camera confirmation."));
            } else if (auto *control = propertyControls_.value(property.id, nullptr)) {
                const QSignalBlocker blocker(control);
                refreshPropertyCombo(control, property, !capturing_ && !shutdownRequested_ && !sequence_->active());
            } else if (auto *value = propertyValues_.value(property.id, nullptr)) {
                static_cast<ElidedLabel *>(value)->setFullText(property.value);
            }
        }
        return;
    }
    while (propertiesLayout_->count() > 0) {
        auto *item = propertiesLayout_->takeAt(0);
        if (item->widget()) item->widget()->deleteLater();
        delete item;
    }
    propertyControls_.clear();
    segmentedPropertyControls_.clear();
    propertyValues_.clear();
    confirmedPropertyValues_.clear();
    pendingSegmentValues_.clear();
    propertySelectable_.clear();
    propertySchema_ = schema;
    for (const auto &property : properties) {
        confirmedPropertyValues_.insert(property.id, property.value);
        const bool segmented = camera_ == sony_ && (property.id == QLatin1String("focus") || property.id == QLatin1String("fileType"));
        propertySelectable_.insert(property.id, property.writable && (segmented || property.choices.contains(property.value)));
        if (segmented) {
            const bool focus = property.id == QLatin1String("focus");
            auto *control = new SegmentedSwitch(focus ? tr("MF") : tr("RAW"), focus ? tr("AF") : tr("JPG"));
            control->setObjectName(QStringLiteral("property_") + property.id);
            refreshPropertySegment(control, property, !capturing_ && !shutdownRequested_ && !sequence_->active());
            propertiesLayout_->addRow(focus ? tr("Focus") : tr("File format"), control);
            segmentedPropertyControls_.insert(property.id, control);
            control->requested = [this, control, id = property.id, focus](int index) {
                const auto value = focus ? (index == 0 ? QStringLiteral("MF") : QStringLiteral("AF-C"))
                                         : (index == 0 ? QStringLiteral("RAW") : QStringLiteral("JPEG"));
                if (!camera_ || !connected_ || value == confirmedPropertyValues_.value(id)) return;
                pendingSegmentValues_.insert(id, value);
                control->setEnabled(false);
                control->setToolTip(tr("Waiting for camera confirmation."));
                camera_->setProperty(id, value);
            };
        } else if (property.writable) {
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
            auto *value = new ElidedLabel(property.value);
            value->setObjectName(QStringLiteral("muted"));
            propertyValues_.insert(property.id, value);
            propertiesLayout_->addRow(property.label, value);
        }
    }
}

void MainWindow::displayImage()
{
    if (image_.isNull()) return;
    viewer_->setPixmap(image_);
    // Update the histogram at most four times per second during live view.
    if (sonyLiveRequested_ && liveInspectionTimer_.isValid() && liveInspectionTimer_.elapsed() < 250) return;
    if (sonyLiveRequested_) liveInspectionTimer_.restart();
    const auto source = sonyLiveRequested_ ? tr("Displayed live view") : tr("Displayed photograph");
    inspection_->setImage(image_.toImage(), source);
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
}

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::Wheel) {
        auto *widget = qobject_cast<QWidget *>(object);
        auto *scroll = findChild<QScrollArea *>(QStringLiteral("sidebarScroll"));
        if (widget && scroll && scroll->widget() && widget->window() == scroll->window() &&
            scroll->widget()->isAncestorOf(widget)) {
            for (QWidget *control = widget; control && control != scroll->widget(); control = control->parentWidget()) {
                if (qobject_cast<QComboBox *>(control) || qobject_cast<QAbstractSpinBox *>(control) ||
                    qobject_cast<QAbstractSlider *>(control) || qobject_cast<QAbstractButton *>(control)) {
                    // Forward to the viewport so focused inputs never change the
                    // camera and the sidebar remains scrollable. Combo popups
                    // are separate windows and retain their normal wheel behavior.
                    auto *wheel = static_cast<QWheelEvent *>(event);
                    const QPointF local = scroll->viewport()->mapFromGlobal(wheel->globalPosition());
                    QWheelEvent forwarded(local, wheel->globalPosition(), wheel->pixelDelta(), wheel->angleDelta(),
                                          wheel->buttons(), wheel->modifiers(), wheel->phase(), wheel->inverted(),
                                          wheel->source(), wheel->pointingDevice());
                    QCoreApplication::sendEvent(scroll->viewport(), &forwarded);
                    return true;
                }
            }
        }
    }
    return QMainWindow::eventFilter(object, event);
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
            for (auto *control : segmentedPropertyControls_) control->setEnabled(false);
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
        static_cast<ElidedLabel *>(destinationLabel_)->setFullText(QDir::toNativeSeparators(directory));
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
