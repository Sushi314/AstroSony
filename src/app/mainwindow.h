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
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void updateProperties(const QList<AstroSony::CameraProperty> &properties);
    void displayImage();
    void log(const QString &message);
    void restoreWindow();
    void saveWindow();

    AstroSony::CameraBackend *camera_;
    QFormLayout *propertiesLayout_;
    QComboBox *cameras_;
    QPushButton *connectionButton_;
    QPushButton *captureButton_;
    QPushButton *cancelButton_;
    QSpinBox *duration_;
    QLabel *status_;
    QLabel *viewerTitle_;
    QLabel *viewer_;
    QLabel *progressText_;
    QProgressBar *progress_;
    QPlainTextEdit *logView_;
    QTimer *progressTimer_;
    QMap<QString, QComboBox *> propertyControls_;
    QMap<QString, QLabel *> propertyValues_;
    QStringList propertySchema_;
    QPixmap image_;
    bool connected_ = false;
    bool capturing_ = false;
    QElapsedTimer captureTimer_;
    int captureDurationMs_ = 0;
};
