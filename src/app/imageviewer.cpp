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
