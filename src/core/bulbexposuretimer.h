#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <functional>
#include <utility>

namespace AstroSony {

// Created and used on the camera worker thread, after the shutter Down command
// succeeds. The callback must send Up; it does not establish camera-side
// confirmation. A disconnect or shutdown must call cancel before teardown.
class BulbExposureTimer final : public QObject {
public:
    using Progress = std::function<void(qint64 elapsedMs, qint64 remainingMs)>;
    using Release = std::function<void(bool cancelled)>;

    explicit BulbExposureTimer(QObject *parent = nullptr) : QObject(parent)
    {
        timer_.setParent(this);
        timer_.setInterval(100);
        timer_.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
    }

    bool start(qint64 durationMs, Progress progress, Release release)
    {
        if (active_ || durationMs <= 0 || !release) return false;
        durationMs_ = durationMs;
        progress_ = std::move(progress);
        release_ = std::move(release);
        active_ = true;
        ++generation_;
        elapsed_.start();
        timer_.setInterval(static_cast<int>(qMin(qint64(100), durationMs_)));
        timer_.start();
        // A progress receiver may cancel immediately. Keep the callable alive
        // while it runs even if cancellation clears the stored callback.
        const auto initialProgress = progress_;
        if (initialProgress) initialProgress(0, durationMs_);
        return true;
    }

    bool active() const { return active_; }

    // Requests Up, even when the interruption is a disconnect or shutdown.
    // The caller must report an unknown outcome if the command cannot be
    // confirmed, and must never treat a cancelled exposure as successful.
    void cancel()
    {
        if (active_) finish(true);
    }

private:
    void tick()
    {
        if (!active_) return;
        const quint64 generation = generation_;
        const qint64 elapsedMs = elapsed_.elapsed();
        const auto progress = progress_;
        if (progress) progress(qMin(elapsedMs, durationMs_), qMax(qint64(0), durationMs_ - elapsedMs));
        if (active_ && generation_ == generation && elapsedMs >= durationMs_) finish(false);
        else if (active_ && generation_ == generation)
            timer_.setInterval(static_cast<int>(qMin(qint64(100), durationMs_ - elapsedMs)));
    }

    void finish(bool cancelled)
    {
        timer_.stop();
        active_ = false;
        progress_ = {};
        auto release = std::move(release_);
        release_ = {};
        if (release) release(cancelled);
    }

    QTimer timer_;
    QElapsedTimer elapsed_;
    qint64 durationMs_ = 0;
    quint64 generation_ = 0;
    bool active_ = false;
    Progress progress_;
    Release release_;
};

} // namespace AstroSony
