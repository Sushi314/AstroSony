#pragma once

#include <QLabel>
#include <QImage>
#include <QPointF>

class QMouseEvent;
class QPaintEvent;
class QResizeEvent;

// Presents the original pixmap without modifying it. QLabel::pixmap() remains
// available to existing callers and tests; zoom and pan are display transforms.
class ImageViewer final : public QLabel {
    Q_OBJECT
public:
    explicit ImageViewer(QWidget *parent = nullptr);

    void setPixmap(const QPixmap &image);
    // Percent is relative to the fitted image, not physical pixels or camera zoom.
    void setScalePercent(int percent);
    int scalePercent() const { return scalePercent_; }
    qreal zoomFactor() const;
    void setCrosshairVisible(bool visible);
    // A transparent, source-sized live-view overlay; never modifies the image.
    void setPeakingOverlay(const QImage &overlay);
    void clearPeakingOverlay();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    qreal fitScale() const;
    void clampPan();

    int scalePercent_ = 100;
    QPointF pan_;
    QPointF dragPosition_;
    bool dragging_ = false;
    bool crosshairVisible_ = false;
    QImage peakingOverlay_;
};
