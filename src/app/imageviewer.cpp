#include "imageviewer.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>

#include <algorithm>

ImageViewer::ImageViewer(QWidget *parent) : QLabel(parent)
{
    setAlignment(Qt::AlignCenter);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
}

void ImageViewer::setPixmap(const QPixmap &image)
{
    const QSize previousSize = pixmap().size();
    QLabel::setPixmap(image);
    if (previousSize != image.size()) {
        pan_ = {};
        peakingOverlay_ = {};
    }
    clampPan();
    update();
}

void ImageViewer::setScalePercent(int percent)
{
    scalePercent_ = std::clamp(percent, 50, 800);
    clampPan();
    update();
}

qreal ImageViewer::fitScale() const
{
    const QSize size = pixmap().size();
    const QRect area = contentsRect();
    if (size.isEmpty() || area.isEmpty()) return 1.0;
    return std::min(qreal(area.width()) / size.width(), qreal(area.height()) / size.height());
}

qreal ImageViewer::zoomFactor() const
{
    return fitScale() * scalePercent_ / 100.0;
}

void ImageViewer::setCrosshairVisible(bool visible)
{
    crosshairVisible_ = visible;
    update();
}

void ImageViewer::setPeakingOverlay(const QImage &overlay)
{
    peakingOverlay_ = !pixmap().isNull() && overlay.size() == pixmap().size()
        ? overlay : QImage{};
    update();
}

void ImageViewer::clearPeakingOverlay()
{
    peakingOverlay_ = {};
    update();
}

void ImageViewer::clampPan()
{
    const QSize size = pixmap().size();
    const QRect area = contentsRect();
    const qreal scale = zoomFactor();
    const qreal maxX = std::max(qreal(0), (size.width() * scale - area.width()) / 2);
    const qreal maxY = std::max(qreal(0), (size.height() * scale - area.height()) / 2);
    pan_.setX(std::clamp(pan_.x(), -maxX, maxX));
    pan_.setY(std::clamp(pan_.y(), -maxY, maxY));
}

void ImageViewer::paintEvent(QPaintEvent *event)
{
    const QPixmap image = pixmap();
    if (image.isNull()) {
        QLabel::paintEvent(event);
    } else {
        QFrame::paintEvent(event);
    }
    QPainter painter(this);
    painter.setClipRect(contentsRect());
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const qreal scale = zoomFactor();
    const QSizeF size(image.width() * scale, image.height() * scale);
    const QPointF origin = QRectF(contentsRect()).center() + pan_ - QPointF(size.width() / 2, size.height() / 2);
    if (!image.isNull()) {
        const QRectF target(origin, size);
        painter.drawPixmap(target, image, QRectF(image.rect()));
        if (!peakingOverlay_.isNull())
            painter.drawImage(target, peakingOverlay_, QRectF(peakingOverlay_.rect()));
    }
    if (crosshairVisible_) {
        painter.setPen(QPen(QColor(220, 180, 95, 180), 1));
        const QPointF center = QRectF(contentsRect()).center();
        painter.drawLine(center + QPointF(-12, 0), center + QPointF(12, 0));
        painter.drawLine(center + QPointF(0, -12), center + QPointF(0, 12));
    }
}

void ImageViewer::resizeEvent(QResizeEvent *event)
{
    QLabel::resizeEvent(event);
    clampPan();
    update();
}

void ImageViewer::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && !pixmap().isNull()) {
        dragging_ = true;
        dragPosition_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QLabel::mousePressEvent(event);
}

void ImageViewer::mouseMoveEvent(QMouseEvent *event)
{
    if (dragging_) {
        pan_ += event->position() - dragPosition_;
        dragPosition_ = event->position();
        clampPan();
        update();
        event->accept();
        return;
    }
    QLabel::mouseMoveEvent(event);
}

void ImageViewer::mouseReleaseEvent(QMouseEvent *event)
{
    if (dragging_ && event->button() == Qt::LeftButton) {
        dragging_ = false;
        unsetCursor();
        event->accept();
        return;
    }
    QLabel::mouseReleaseEvent(event);
}
