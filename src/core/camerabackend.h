#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

namespace AstroSony {

struct CameraInfo {
    QString id;
    QString name;
    bool simulated = false;
};

struct CameraProperty {
    QString id;
    QString label;
    QString value;
    QStringList choices;
    bool writable = false;
};

// The backend owns its asynchronous operations. Call its methods on its owning
// thread; implementations report only confirmed state through signals.
class CameraBackend : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~CameraBackend() override = default;

    virtual void discover() = 0;
    virtual void connectCamera(const QString &id) = 0;
    virtual void disconnectCamera() = 0;
    virtual void setProperty(const QString &id, const QString &value) = 0;
    virtual void capture(int exposureMs) = 0;
    virtual void cancelCapture() = 0;

signals:
    void camerasDiscovered(const QList<AstroSony::CameraInfo> &cameras);
    void connectionChanged(bool connected);
    void propertiesChanged(const QList<AstroSony::CameraProperty> &properties);
    void captureStarted(int exposureMs);
    // A displayable preview held in memory. This is not a scientific original;
    // a future transfer/storage API must preserve original camera files separately.
    void captureFinished(const QByteArray &previewData);
    void captureCancelled();
    void errorOccurred(const QString &message);
};

} // namespace AstroSony

Q_DECLARE_METATYPE(AstroSony::CameraInfo)
Q_DECLARE_METATYPE(AstroSony::CameraProperty)
