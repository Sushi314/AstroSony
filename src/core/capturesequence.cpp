#include "capturesequence.h"

#include <QtGlobal>

namespace AstroSony {
CaptureSequence::CaptureSequence(QObject *parent) : QObject(parent)
{
    delayTimer_.setSingleShot(true);
    tickTimer_.setInterval(200);
    connect(&delayTimer_, &QTimer::timeout, this, &CaptureSequence::beginFrame);
    connect(&tickTimer_, &QTimer::timeout, this, &CaptureSequence::updateProgress);
}

bool CaptureSequence::start(int frames, int delayMs, qint64 exposureMs)
{
    if (active_ || frames < 1 || delayMs < 0 || exposureMs < 0) return false;
    total_ = frames;
    completed_ = 0;
    delayMs_ = delayMs;
    exposureMs_ = exposureMs;
    stopping_ = false;
    active_ = true;
    tickTimer_.start();
    beginFrame();
    return true;
}

void CaptureSequence::beginFrame()
{
    if (!active_ || stopping_) return;
    waiting_ = false;
    frameTimer_.start();
    updateProgress();
    emit captureRequested();
}

void CaptureSequence::captureResult(bool success)
{
    if (!active_ || waiting_) return;
    if (!success) { finish(false, tr("Capture failed or its outcome is unknown.")); return; }
    ++completed_;
    if (stopping_) { finish(false, tr("Sequence stopped.")); return; }
    if (completed_ == total_) { finish(true, tr("Sequence complete.")); return; }
    waiting_ = true;
    delayClock_.start();
    delayTimer_.start(delayMs_);
    updateProgress();
}

void CaptureSequence::stop()
{
    if (!active_) return;
    stopping_ = true;
    if (waiting_) { finish(false, tr("Sequence stopped.")); return; }
    emit cancelRequested();
}

void CaptureSequence::interrupted()
{
    if (active_) finish(false, tr("Sequence interrupted; capture outcome may be unknown."));
}

void CaptureSequence::updateProgress()
{
    if (!active_) return;
    const qint64 exposureRemaining = waiting_ ? 0 : qMax<qint64>(0, exposureMs_ - frameTimer_.elapsed());
    const qint64 waitRemaining = waiting_ ? qMax<qint64>(0, delayMs_ - delayClock_.elapsed()) : 0;
    const int remainingFrames = total_ - completed_ - (waiting_ ? 0 : 1);
    const qint64 estimate = exposureRemaining + waitRemaining + qint64(remainingFrames) * exposureMs_
        + qint64(qMax(0, remainingFrames - (waiting_ ? 1 : 0))) * delayMs_;
    emit progressChanged(qMin(total_, completed_ + 1), completed_, total_, exposureRemaining, estimate);
}

void CaptureSequence::finish(bool completed, const QString &reason)
{
    delayTimer_.stop();
    tickTimer_.stop();
    active_ = false;
    waiting_ = false;
    emit progressChanged(completed_, completed_, total_, 0, 0);
    emit finished(completed, reason);
}
}
