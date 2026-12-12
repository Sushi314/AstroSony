#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

namespace AstroSony {

// Coordinates user-requested exposures; it never talks to a camera itself.
// A subsequent request is issued only after the previous transfer succeeds.
class CaptureSequence final : public QObject {
    Q_OBJECT
public:
    explicit CaptureSequence(QObject *parent = nullptr);
    bool start(int frames, int delayMs, qint64 exposureMs);
    void stop();
    void captureResult(bool success);
    void interrupted();
    bool active() const { return active_; }

signals:
    void captureRequested();
    void cancelRequested();
    void progressChanged(int current, int completed, int total,
                         qint64 exposureRemainingMs, qint64 estimatedRemainingMs);
    void finished(bool completed, const QString &reason);

private:
    void beginFrame();
    void updateProgress();
    void finish(bool completed, const QString &reason);
    QTimer delayTimer_;
    QTimer tickTimer_;
    QElapsedTimer frameTimer_;
    QElapsedTimer delayClock_;
    int total_ = 0;
    int completed_ = 0;
    int delayMs_ = 0;
    qint64 exposureMs_ = 0;
    bool active_ = false;
    bool waiting_ = false;
    bool stopping_ = false;
};
}
