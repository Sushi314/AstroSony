#pragma once

#include <QImage>
#include <QObject>
#include <QThread>

namespace AstroSony {

// Live-view-only edge overlay. At most one frame is processed and one newer
// frame retained; camera acquisition and the GUI never wait for filtering.
class FocusPeaking final : public QObject {
    Q_OBJECT
public:
    explicit FocusPeaking(QObject *parent = nullptr);
    ~FocusPeaking() override;
    void request(const QImage &frame);
    void cancel();

    // Also exposed for deterministic, hardware-independent testing.
    static QImage overlay(const QImage &frame);

signals:
    void ready(const QImage &frame, const QImage &overlay);
    void process(const QImage &frame, quint64 epoch);

private:
    void start(const QImage &frame);
    QThread thread_;
    bool running_ = false;
    quint64 epoch_ = 0;
    QImage pending_;
};

} // namespace AstroSony
