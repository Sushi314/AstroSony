#include "inspectioncontrols.h"

#include <QComboBox>
#include <QLabel>
#include <QPainter>
#include <QThread>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>

namespace AstroSony {
class HistogramCombo final : public QComboBox {
public:
    using QComboBox::QComboBox;
protected:
    void paintEvent(QPaintEvent *event) override {
        QComboBox::paintEvent(event);
        QPainter painter(this);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(198, 203, 209));
        const QPointF center(width() - 12.0, height() / 2.0);
        painter.drawPolygon(QPolygonF{center + QPointF(-4, -2), center + QPointF(4, -2), center + QPointF(0, 2)});
    }
};
using Bins = std::array<quint64, 256>;
struct Histogram { Bins red{}, green{}, blue{}, luminance{}; };

class HistogramPlot final : public QWidget {
public:
    explicit HistogramPlot(QWidget *parent = nullptr) : QWidget(parent) { setFixedHeight(72); }
    void setData(const Histogram &histogram) { histogram_ = histogram; update(); }
    void setRgb(bool rgb) { rgb_ = rgb; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(15, 17, 20));
        quint64 maximum = 0;
        const auto scan = [&](const Bins &bins) { for (const auto n : bins) maximum = std::max(maximum, n); };
        if (rgb_) { scan(histogram_.red); scan(histogram_.green); scan(histogram_.blue); }
        else scan(histogram_.luminance);
        if (!maximum) return;
        const auto denom = std::log1p(double(maximum));
        const auto draw = [&](const Bins &bins, const QColor &color) {
            QPolygonF line;
            line.reserve(256);
            for (int i = 0; i < 256; ++i)
                line << QPointF(i * (width() - 1.0) / 255.0,
                                (height() - 1.0) * (1.0 - std::log1p(double(bins[i])) / denom));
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
    Histogram histogram_;
    bool rgb_ = false;
};

class HistogramWorker final : public QThread {
public:
    QImage input;
    Histogram histogram;
    void run() override {
        histogram = {};
        if (input.isNull()) return;
        const QImage rgb = input.convertToFormat(QImage::Format_RGB32);
        // Two-dimensional sampling avoids scanning a large preview for each frame.
        const int step = std::max(1, int(std::sqrt(double(rgb.width()) * rgb.height() / 250000.0)));
        for (int y = 0; y < rgb.height(); y += step) {
            const auto *row = reinterpret_cast<const QRgb *>(rgb.constScanLine(y));
            for (int x = 0; x < rgb.width(); x += step) {
                const QRgb pixel = row[x];
                ++histogram.red[qRed(pixel)];
                ++histogram.green[qGreen(pixel)];
                ++histogram.blue[qBlue(pixel)];
                ++histogram.luminance[qGray(pixel)];
            }
        }
    }
};

InspectionControls::InspectionControls(QWidget *parent) : QWidget(parent), worker_(new HistogramWorker)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(4);
    toggle_ = new QToolButton(this);
    toggle_->setText(tr("Histogram"));
    toggle_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggle_->setArrowType(Qt::RightArrow);
    toggle_->setCheckable(true);
    outer->addWidget(toggle_);
    body_ = new QWidget(this);
    auto *layout = new QVBoxLayout(body_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    source_ = new QLabel(tr("Displayed image"), body_);
    layout->addWidget(source_);
    plot_ = new HistogramPlot(body_);
    layout->addWidget(plot_);
    channels_ = new HistogramCombo(body_);
    channels_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    channels_->addItems({tr("Luminance"), tr("RGB")});
    layout->addWidget(channels_);
    outer->addWidget(body_);
    body_->hide();
    connect(toggle_, &QToolButton::toggled, this, [this](bool open) {
        body_->setVisible(open);
        toggle_->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
    });
    connect(channels_, &QComboBox::currentIndexChanged, this, [this](int index) { plot_->setRgb(index == 1); });
    connect(worker_, &QThread::finished, this, &InspectionControls::finished);
}

InspectionControls::~InspectionControls() { worker_->wait(); delete worker_; }
void InspectionControls::cancel() { ++revision_; dirty_ = false; image_ = {}; plot_->setData({}); source_->setText(tr("Displayed image")); }
void InspectionControls::setImage(const QImage &image, const QString &description)
{
    image_ = image;
    source_->setText(description);
    ++revision_;
    dirty_ = true;
    if (!busy_) startPending();
}
void InspectionControls::startPending()
{
    if (!dirty_ || image_.isNull()) return;
    dirty_ = false;
    runningRevision_ = revision_;
    worker_->input = image_;
    busy_ = true;
    worker_->start(QThread::LowPriority);
}
void InspectionControls::finished()
{
    if (runningRevision_ == revision_) plot_->setData(worker_->histogram);
    busy_ = false;
    startPending();
}
}
