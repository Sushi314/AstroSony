#pragma once

#include "core/imageanalysis.h"
#include "core/rawimageloader.h"
#include <QImage>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QThread;
class QToolButton;

namespace AstroSony {

class HistogramPlot;
class InspectionWorker;

// Preview-only inspection. The source remains unchanged. Heavy work is
// coalesced and performed on a worker, independently of the camera worker.
class InspectionControls final : public QWidget {
    Q_OBJECT
public:
    explicit InspectionControls(QWidget *parent = nullptr);
    ~InspectionControls() override;
    void setImage(const QImage &image, const QString &sourceDescription);
    void setRawImage(RawFramePtr frame);
    // Invalidate any in-flight result immediately when the viewer changes source.
    void cancel();
    bool stretchEnabled() const;

signals:
    void displayReady(const QImage &image);

private:
    void requestUpdate();
    void startPending();
    void finished();
    void updateParameters();
    void applyParameters(const DisplayStretch &parameters);

    QToolButton *toggle_ = nullptr;
    QWidget *body_ = nullptr;
    QLabel *source_ = nullptr;
    QLabel *clipping_ = nullptr;
    HistogramPlot *plot_ = nullptr;
    QComboBox *channels_ = nullptr;
    QCheckBox *enabled_ = nullptr;
    QPushButton *automatic_ = nullptr;
    QDoubleSpinBox *black_ = nullptr;
    QDoubleSpinBox *white_ = nullptr;
    QDoubleSpinBox *midtone_ = nullptr;
    InspectionWorker *worker_ = nullptr;
    QImage image_;
    RawFramePtr raw_;
    QString description_;
    ImageHistogram histogram_;
    DisplayStretch parameters_;
    quint64 revision_ = 0;
    quint64 runningRevision_ = 0;
    bool dirty_ = false;
    bool busy_ = false;
};
} // namespace AstroSony
