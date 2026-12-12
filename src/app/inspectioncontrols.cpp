#include "inspectioncontrols.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <utility>

namespace AstroSony {
class HistogramPlot final : public QWidget {
public:
    explicit HistogramPlot(QWidget *parent = nullptr) : QWidget(parent) { setMinimumHeight(66); setMaximumHeight(85); }
    void setData(const ImageHistogram &histogram) { histogram_ = histogram; update(); }
    void setRgb(bool rgb) { rgb_ = rgb; update(); }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(15, 17, 20));
        if (!histogram_.samples) return;
        quint64 maximum = 1;
        const auto scan = [&](const auto &bins) { for (auto n : bins) maximum = std::max(maximum, n); };
        if (rgb_) { scan(histogram_.red); scan(histogram_.green); scan(histogram_.blue); }
        else scan(histogram_.luminance);
        const double denom = std::log1p(double(maximum));
        const auto draw = [&](const auto &bins, QColor color) {
            QPolygonF line;
            line.reserve(256);
            for (int i = 0; i < 256; ++i) {
                const auto x = i * (width() - 1.0) / 255.0;
                const auto y = (height() - 1.0) * (1.0 - std::log1p(double(bins[i])) / denom);
                line << QPointF(x, y);
            }
            painter.setPen(QPen(color, 1));
            painter.drawPolyline(line);
        };
        if (rgb_) {
            draw(histogram_.red, QColor(226, 94, 94));
            draw(histogram_.green, QColor(101, 194, 127));
            draw(histogram_.blue, QColor(103, 150, 232));
        } else draw(histogram_.luminance, QColor(209, 215, 223));
    }
private:
    ImageHistogram histogram_;
    bool rgb_ = false;
};

class InspectionWorker final : public QThread {
public:
    QImage input, output;
    RawFramePtr raw;
    DisplayStretch stretch;
    ImageHistogram histogram;
    bool enabled = false;
    void run() override
    {
        if (raw) {
            histogram = rawHistogram(*raw);
            output = stretchRaw(*raw, enabled ? stretch : DisplayStretch{});
        } else {
            histogram = imageHistogram(input);
            output = enabled ? stretchImage(input, stretch) : input;
        }
    }
};

InspectionControls::InspectionControls(QWidget *parent) : QWidget(parent), worker_(new InspectionWorker)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(4);
    toggle_ = new QToolButton(this);
    toggle_->setText(tr("Histogram / Stretch"));
    toggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle_->setArrowType(Qt::RightArrow);
    toggle_->setCheckable(true);
    outer->addWidget(toggle_);
    body_ = new QWidget(this);
    auto *bodyLayout = new QVBoxLayout(body_);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(4);
    source_ = new QLabel(tr("No image"), body_);
    source_->setWordWrap(true);
    bodyLayout->addWidget(source_);
    plot_ = new HistogramPlot(body_);
    bodyLayout->addWidget(plot_);
    auto *histogramRow = new QHBoxLayout;
    channels_ = new QComboBox(body_);
    channels_->addItems({tr("Luminance"), tr("RGB")});
    histogramRow->addWidget(channels_);
    clipping_ = new QLabel(body_);
    clipping_->setWordWrap(true);
    histogramRow->addWidget(clipping_, 1);
    bodyLayout->addLayout(histogramRow);
    enabled_ = new QCheckBox(tr("Display stretch"), body_);
    bodyLayout->addWidget(enabled_);
    auto *values = new QHBoxLayout;
    const auto addValue = [&](const QString &text, double initial, double minimum, double maximum) {
        auto *column = new QVBoxLayout;
        column->setSpacing(2);
        column->addWidget(new QLabel(text, body_));
        auto *spin = new QDoubleSpinBox(body_);
        spin->setDecimals(3);
        spin->setSingleStep(0.01);
        spin->setRange(minimum, maximum);
        spin->setValue(initial);
        column->addWidget(spin);
        values->addLayout(column);
        return spin;
    };
    black_ = addValue(tr("Black"), 0, 0, 0.999);
    white_ = addValue(tr("White"), 1, 0.001, 1);
    midtone_ = addValue(tr("Midtone"), 0.5, 0.001, 0.999);
    bodyLayout->addLayout(values);
    auto *buttons = new QHBoxLayout;
    automatic_ = new QPushButton(tr("Auto"), body_);
    automatic_->setEnabled(false);
    auto *reset = new QPushButton(tr("Reset"), body_);
    buttons->addWidget(automatic_);
    buttons->addWidget(reset);
    bodyLayout->addLayout(buttons);
    outer->addWidget(body_);
    body_->hide();
    connect(toggle_, &QToolButton::toggled, this, [this](bool open) {
        body_->setVisible(open);
        toggle_->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(channels_, &QComboBox::currentIndexChanged, this, [this](int i) { plot_->setRgb(i == 1); });
    connect(enabled_, &QCheckBox::toggled, this, [this] { requestUpdate(); });
    for (auto *spin : {black_, white_, midtone_})
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this] { updateParameters(); });
    connect(automatic_, &QPushButton::clicked, this, [this] {
        applyParameters(automaticStretch(histogram_));
        enabled_->setChecked(true);
        requestUpdate();
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        applyParameters({});
        enabled_->setChecked(false);
        requestUpdate();
    });
    connect(worker_, &QThread::finished, this, &InspectionControls::finished);
}

InspectionControls::~InspectionControls()
{
    worker_->wait();
    delete worker_;
}

void InspectionControls::cancel()
{
    ++revision_;
    dirty_ = false;
    image_ = {};
    raw_.clear();
    histogram_ = {};
    description_.clear();
    source_->setText(tr("No image"));
    plot_->setData(histogram_);
    clipping_->clear();
    automatic_->setEnabled(false);
}

bool InspectionControls::stretchEnabled() const
{
    return enabled_->isChecked();
}

void InspectionControls::setImage(const QImage &image, const QString &sourceDescription)
{
    image_ = image;
    raw_.clear();
    histogram_ = {};
    plot_->setData(histogram_);
    clipping_->setText(tr("Calculating…"));
    automatic_->setEnabled(false);
    description_ = sourceDescription;
    source_->setText(sourceDescription);
    channels_->setItemText(0, tr("Luminance"));
    channels_->setEnabled(true);
    requestUpdate();
}

void InspectionControls::setRawImage(RawFramePtr frame)
{
    image_ = {};
    raw_ = std::move(frame);
    histogram_ = {};
    plot_->setData(histogram_);
    clipping_->setText(tr("Calculating…"));
    automatic_->setEnabled(false);
    description_ = tr("RAW sensor mosaic · linear; normalized to reported black/white levels");
    source_->setText(description_);
    channels_->setCurrentIndex(0);
    channels_->setItemText(0, tr("Sensor samples"));
    channels_->setEnabled(false);
    requestUpdate();
}

void InspectionControls::applyParameters(const DisplayStretch &p)
{
    parameters_ = p;
    const QSignalBlocker b1(black_), b2(white_), b3(midtone_);
    black_->setValue(p.black);
    white_->setValue(p.white);
    midtone_->setValue(p.midtone);
}

void InspectionControls::updateParameters()
{
    const DisplayStretch proposed{black_->value(), white_->value(), midtone_->value()};
    if (proposed.valid()) { parameters_ = proposed; requestUpdate(); }
    else clipping_->setText(tr("Black must be below white"));
}

void InspectionControls::requestUpdate()
{
    ++revision_;
    dirty_ = true;
    if (!busy_) startPending();
}

void InspectionControls::startPending()
{
    if (!dirty_ || (image_.isNull() && !raw_)) return;
    dirty_ = false;
    runningRevision_ = revision_;
    worker_->input = image_;
    worker_->raw = raw_;
    worker_->stretch = parameters_;
    worker_->enabled = enabled_->isChecked();
    busy_ = true;
    worker_->start();
}

void InspectionControls::finished()
{
    if (runningRevision_ == revision_) {
        histogram_ = worker_->histogram;
        plot_->setData(histogram_);
        automatic_->setEnabled(histogram_.samples > 0);
        clipping_->setText(worker_->output.isNull() ? tr("Cannot normalize sensor levels") : tr("Black %1 · White %2%3%4")
            .arg(histogram_.shadowClipped).arg(histogram_.highlightClipped)
            .arg(histogram_.sampled ? tr(" (sampled)") : QString())
            .arg(worker_->raw ? tr(" (estimated)") : QString()));
        emit displayReady(worker_->output);
    }
    busy_ = false;
    startPending();
}
} // namespace AstroSony
