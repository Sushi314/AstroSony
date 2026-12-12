#pragma once

#include <QImage>
#include <QWidget>

class QLabel;
class QComboBox;
class QToolButton;

namespace AstroSony {
class HistogramPlot;
class HistogramWorker;

// Histogram of the displayed preview only. Sampling occurs off the GUI thread.
class InspectionControls final : public QWidget {
    Q_OBJECT
public:
    explicit InspectionControls(QWidget *parent = nullptr);
    ~InspectionControls() override;
    void setImage(const QImage &image, const QString &description);
    void cancel();
private:
    void startPending();
    void finished();
    QToolButton *toggle_ = nullptr;
    QWidget *body_ = nullptr;
    QLabel *source_ = nullptr;
    QComboBox *channels_ = nullptr;
    HistogramPlot *plot_ = nullptr;
    HistogramWorker *worker_ = nullptr;
    QImage image_;
    quint64 revision_ = 0;
    quint64 runningRevision_ = 0;
    bool dirty_ = false;
    bool busy_ = false;
};
}
