#pragma once

#include <QLabel>
#include <QPointF>

class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QWheelEvent;

// Presents the original pixmap without modifying it. QLabel::pixmap() remains
// available to existing callers and tests; zoom and pan are display transforms.
class ImageViewer final : public QLabel {
    Q_OBJECT
public:
    explicit ImageViewer(QWidget *parent = nullptr);

    void setPixmap(const QPixmap &image);
    void fitToWindow();
    void actualPixels();
    bool isFitToWindow() const { return fit_; }
    qreal zoomFactor() const;
    void setCrosshairVisible(bool visible);
    void setStarSelectionEnabled(bool enabled);
    void zoomTo(const QPointF &imagePoint, qreal scale);

signals:
    void starSelected(const QPoint &imagePoint);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    qreal fitScale() const;
    void clampPan();

    bool fit_ = true;
    qreal scale_ = 1.0;
    QPointF pan_;
    QPointF dragPosition_;
    bool dragging_ = false;
    bool crosshairVisible_ = false;
    bool starSelectionEnabled_ = false;
};
