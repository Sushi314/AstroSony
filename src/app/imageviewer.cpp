#include "imageviewer.h"

#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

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
    }
    clampPan();
    update();
}

void ImageViewer::fitToWindow()
{
    fit_ = true;
    pan_ = {};
    update();
}

void ImageViewer::actualPixels()
{
    fit_ = false;
    // One image pixel occupies one physical screen pixel.
    scale_ = 1.0 / devicePixelRatioF();
    pan_ = {};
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
    return fit_ ? fitScale() : scale_;
}

void ImageViewer::setCrosshairVisible(bool visible)
{
    crosshairVisible_ = visible;
    update();
}

void ImageViewer::setStarSelectionEnabled(bool enabled)
{
    starSelectionEnabled_ = enabled;
    setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
}

void ImageViewer::zoomTo(const QPointF &imagePoint, qreal scale)
{
    if (pixmap().isNull()) return;
    fit_ = false;
    scale_ = std::clamp(scale, qreal(0.01), qreal(32));
    const QPointF imageCenter(pixmap().width() / 2.0, pixmap().height() / 2.0);
    pan_ = (imageCenter - imagePoint) * scale_;
    clampPan();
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
        return;
    }
    QFrame::paintEvent(event);
    QPainter painter(this);
    painter.setClipRect(contentsRect());
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    const qreal scale = zoomFactor();
    const QSizeF size(image.width() * scale, image.height() * scale);
    const QPointF origin = QRectF(contentsRect()).center() + pan_ - QPointF(size.width() / 2, size.height() / 2);
    painter.drawPixmap(QRectF(origin, size), image, QRectF(image.rect()));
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

void ImageViewer::wheelEvent(QWheelEvent *event)
{
    if (pixmap().isNull() || event->angleDelta().y() == 0) {
        QLabel::wheelEvent(event);
        return;
    }
    const qreal previous = zoomFactor();
    const qreal next = std::clamp(previous * std::pow(1.2, event->angleDelta().y() / 120.0), qreal(0.01), qreal(32));
    const QPointF relative = event->position() - QRectF(contentsRect()).center();
    pan_ = relative - (relative - pan_) * (next / previous);
    fit_ = false;
    scale_ = next;
    clampPan();
    update();
    event->accept();
}

void ImageViewer::mousePressEvent(QMouseEvent *event)
{
    if (starSelectionEnabled_ && event->button() == Qt::LeftButton && !pixmap().isNull()) {
        const auto scale = zoomFactor();
        const QSizeF size(pixmap().width() * scale, pixmap().height() * scale);
        const QPointF origin = QRectF(contentsRect()).center() + pan_ - QPointF(size.width() / 2, size.height() / 2);
        const QPointF point = (event->position() - origin) / scale;
        if (point.x() >= 0 && point.y() >= 0 && point.x() < pixmap().width() && point.y() < pixmap().height())
            emit starSelected(QPoint(int(point.x()), int(point.y())));
        event->accept();
        return;
    }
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
