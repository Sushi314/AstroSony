#include "focuswidget.h"

#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <vector>

namespace AstroSony {
class FocusWidget::Graph final : public QWidget {
public:
    explicit Graph(QWidget *parent) : QWidget(parent) { setMinimumHeight(48); setMaximumHeight(72); }
    void append(double value) {
        values_.push_back(value);
        if (values_.size() > 40) values_.erase(values_.begin());
        update();
    }
    void clear() { values_.clear(); update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF area = rect().adjusted(1, 3, -1, -3);
        p.fillRect(area, QColor(20, 22, 25));
        p.setPen(QColor(62, 65, 70));
        p.drawRect(area);
        if (values_.empty()) return;
        auto [minimum, maximum] = std::minmax_element(values_.begin(), values_.end());
        const double range = std::max(0.2, *maximum - *minimum);
        const double lower = (*minimum + *maximum) / 2.0 - range * 0.6;
        const double upper = (*minimum + *maximum) / 2.0 + range * 0.6;
        const QRectF plot = area.adjusted(5, 6, -5, -6);
        QPolygonF line;
        for (size_t i = 0; i < values_.size(); ++i) {
            const double x = plot.left() + plot.width() * i / std::max<size_t>(1, values_.size() - 1);
            const double y = plot.bottom() - plot.height() * (values_[i] - lower) / (upper - lower);
            line << QPointF(x, y);
        }
        p.setPen(QPen(QColor(102, 183, 185), 1.5));
        if (line.size() > 1) p.drawPolyline(line);
        else p.drawEllipse(line.first(), 2, 2);
    }
private:
    std::vector<double> values_;
};

FocusWidget::FocusWidget(QWidget *parent) : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(3);
    source_ = new QLabel(tr("Select a star to measure focus"), this);
    metrics_ = new QLabel(this);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    auto *historyLabel = new QLabel(tr("HFR history · pixels"), this);
    graph_ = new Graph(this);
    layout->addWidget(source_);
    layout->addWidget(metrics_);
    layout->addWidget(status_);
    layout->addWidget(historyLabel);
    layout->addWidget(graph_);
}

void FocusWidget::setMeasurement(const FocusMeasurement &measurement, const QString &source)
{
    if (source != sourceName_) {
        graph_->clear();
        sourceName_ = source;
    }
    source_->setText(source);
    if (!measurement.valid || !std::isfinite(measurement.hfr) || !std::isfinite(measurement.fwhm)) {
        metrics_->clear();
        status_->setText(measurement.reason.isEmpty() ? tr("Focus measurement unavailable") : measurement.reason);
        return;
    }
    metrics_->setText(tr("HFR %1 px   FWHM %2 px").arg(measurement.hfr, 0, 'f', 2).arg(measurement.fwhm, 0, 'f', 2));
    status_->clear();
    graph_->append(measurement.hfr);
}

void FocusWidget::clearMeasurements()
{
    graph_->clear();
    sourceName_.clear();
    source_->setText(tr("Select a star to measure focus"));
    metrics_->clear();
    status_->clear();
}
} // namespace AstroSony
