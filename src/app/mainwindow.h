#pragma once

#include <QMainWindow>
#include <QElapsedTimer>
#include <QList>
#include <QMap>
#include <QPixmap>
#include <QStringList>

namespace AstroSony { class CameraBackend; struct CameraProperty; }
class QComboBox;
class QFormLayout;
class QLabel;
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
    QSpinBox *duration_;
    QWidget *simulatorExposure_;
    QWidget *sonyControls_;
    QLabel *status_;
    QLabel *backendLabel_;
    QLabel *description_;
    QLabel *note_;
    QLabel *destinationLabel_;
    QLabel *statusKind_;
    QLabel *statusDetail_;
    QLabel *viewerTitle_;
    QLabel *viewer_;
    QLabel *progressText_;
    QProgressBar *progress_;
    QPlainTextEdit *logView_;
    QTimer *progressTimer_;
    QMap<QString, QComboBox *> propertyControls_;
    QMap<QString, QLabel *> propertyValues_;
    QMap<QString, QString> confirmedPropertyValues_;
    QStringList propertySchema_;
    QPixmap image_;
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
};
