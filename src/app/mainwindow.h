#pragma once

#include <QMainWindow>
#include <QElapsedTimer>
#include <QList>
#include <QMap>
#include <QPixmap>
#include <QStringList>
#include "core/rawimageloader.h"

namespace AstroSony { class CameraBackend; class CaptureSequence; class ImagePreview; class InspectionControls; class FocusWidget; class FocusProcessor; class FitsWriter; struct CameraProperty; }
class ImageViewer;
class QComboBox;
class QFormLayout;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTimer;
class QResizeEvent;
class QCloseEvent;

class MainWindow final : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr, bool enableSony = true);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void updateProperties(const QList<AstroSony::CameraProperty> &properties);
    void discoverCameras();
    void attachBackend(AstroSony::CameraBackend *backend, bool simulated);
    void updateSelection();
    void updateConnectionControls();
    void finishSonyShutdown(bool clean);
    void displayImage();
    void log(const QString &message);
    void restoreWindow();
    void saveWindow();

    AstroSony::CameraBackend *camera_;
    AstroSony::CameraBackend *simulator_;
    AstroSony::CameraBackend *sony_;
    QFormLayout *propertiesLayout_;
    QComboBox *cameras_;
    QPushButton *connectionButton_;
    QPushButton *refreshButton_;
    QPushButton *captureButton_;
    QPushButton *cancelButton_;
    QPushButton *liveButton_;
    QPushButton *sonyCaptureButton_;
    QPushButton *destinationButton_;
    QPushButton *sequenceStopButton_;
    QPushButton *latestButton_;
    QSpinBox *duration_;
    QSpinBox *bulbDuration_;
    QSpinBox *frameCount_;
    QSpinBox *interval_;
    QComboBox *captureMode_;
    QComboBox *frameType_;
    QFormLayout *sonyAcquisitionLayout_;
    QWidget *simulatorExposure_;
    QWidget *sonyControls_;
    QLabel *status_;
    QLabel *backendLabel_;
    QLabel *description_;
    QLabel *note_;
    QLabel *destinationLabel_;
    QLabel *sequenceStatus_;
    QLabel *statusKind_;
    QLabel *statusDetail_;
    QLabel *viewerTitle_;
    ImageViewer *viewer_;
    QLabel *progressText_;
    QProgressBar *progress_;
    QPlainTextEdit *logView_;
    QTimer *progressTimer_;
    AstroSony::CaptureSequence *sequence_;
    AstroSony::ImagePreview *imagePreview_;
    AstroSony::ImagePreview *historyPreview_;
    AstroSony::RawImageLoader *rawLoader_;
    AstroSony::FitsWriter *fitsWriter_;
    AstroSony::InspectionControls *inspection_;
    AstroSony::FocusWidget *focusWidget_;
    AstroSony::FocusProcessor *focusProcessor_;
    AstroSony::RawFramePtr rawFrame_;
    QPushButton *rawButton_;
    QPushButton *fitsButton_;
    QString displayedPath_;
    QPoint selectedStar_;
    bool focusTracking_ = false;
    bool rawRenderPending_ = false;
    QElapsedTimer focusUpdateTimer_;
    QElapsedTimer liveInspectionTimer_;
    QListWidget *historyList_;
    QStringList historyQueue_;
    bool historyLoading_ = false;
    bool inspectingHistory_ = false;
    QMap<QString, QComboBox *> propertyControls_;
    QMap<QString, QLabel *> propertyValues_;
    QMap<QString, QString> confirmedPropertyValues_;
    QMap<QString, bool> propertySelectable_;
    QStringList propertySchema_;
    QPixmap image_;
    QPixmap latestImage_;
    QString latestPath_;
    bool connected_ = false;
    bool connectionPending_ = false;
    bool sonyDiscoveryPending_ = false;
    bool sonyBusy_ = false;
    bool sonyReconnecting_ = false;
    bool sonyCancelPending_ = false;
    bool sonyLiveRequested_ = false;
    bool sonyCapturePending_ = false;
    quint64 sonyConnectionAttempt_ = 0;
    QString saveDirectory_;
    bool shutdownRequested_ = false;
    bool shutdownFinished_ = false;
    bool capturing_ = false;
    QElapsedTimer captureTimer_;
    int captureDurationMs_ = 0;
    qint64 sequenceExposureMs_ = 0;
};
