#pragma once

#include "camerabackend.h"

#include <QTimer>

namespace AstroSony {

class SimulatedCamera final : public CameraBackend {
    Q_OBJECT
public:
    explicit SimulatedCamera(QObject *parent = nullptr);

    void discover() override;
    void connectCamera(const QString &id) override;
    void disconnectCamera() override;
    void setProperty(const QString &id, const QString &value) override;
    void capture(int exposureMs) override;
    void cancelCapture() override;

private:
    bool connected_ = false;
    QList<CameraProperty> properties_;
    QTimer exposureTimer_;
};

} // namespace AstroSony
