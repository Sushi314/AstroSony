// Explicitly invoked physical-camera exercise. This target is never a CTest.
#include "core/sonycamera.h"
#include "core/capturesequence.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QMap>
#include <QSaveFile>
#include <QTextStream>
#include <QThread>
#include <functional>

using namespace AstroSony;

namespace {
class HardwareRun final : public QObject {
public:
    explicit HardwareRun(const QString &directory) : root_(directory), camera_(this)
    {
        log_.setFileName(QDir(root_).filePath(QStringLiteral("hardware-%1.log")
                         .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")))));
        if (!log_.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::NewOnly))
            qFatal("Cannot create hardware diagnostic log");
        connect(&camera_, &CameraBackend::camerasDiscovered, this, [this](const QList<CameraInfo> &list) {
            cameras_ = list; ++discoveryRevision_;
        });
        connect(&camera_, &CameraBackend::connectionChanged, this, [this](bool value) {
            connected_ = value; say(QStringLiteral("Connection: %1").arg(value ? "connected" : "disconnected"));
            if (!value) properties_.clear();
        });
        connect(&camera_, &CameraBackend::propertiesChanged, this, [this](const QList<CameraProperty> &properties) {
            properties_.clear();
            for (const auto &p : properties) properties_.insert(p.id, p);
        });
        connect(&camera_, &SonyCamera::diagnosticMessage, this, [this](const QString &s) { say(QStringLiteral("SDK: ") + s); });
        connect(&camera_, &SonyCamera::statusChanged, this, [this](const QString &s) { say(QStringLiteral("Status: ") + s); });
        connect(&camera_, &SonyCamera::captureStateChanged, this, [this](bool, const QString &s) { say(QStringLiteral("Capture: ") + s); });
        connect(&camera_, &CameraBackend::errorOccurred, this, [this](const QString &s) { lastError_ = s; say(QStringLiteral("ERROR: ") + s); });
        connect(&camera_, &SonyCamera::fileTransferred, this, [this](const QString &s) { transfers_.append(s); say(QStringLiteral("Transferred: ") + s); });
        connect(&camera_, &SonyCamera::captureOutcome, this, [this](bool ok) { outcome_ = ok; ++outcomeRevision_; });
        connect(&camera_, &SonyCamera::shutdownFinished, this, [this] { shutdownFinished_ = true; });
        connect(&camera_, &SonyCamera::shutdownDeferred, this, [this] { shutdownDeferred_ = true; });
    }

    void say(const QString &message)
    {
        const QString line = QDateTime::currentDateTime().toString(Qt::ISODateWithMs) + QStringLiteral(" ") + message;
        QTextStream(stdout) << line << Qt::endl;
        QTextStream stream(&log_); stream << line << Qt::endl;
    }

    bool waitFor(const std::function<bool()> &predicate, int timeoutMs)
    {
        QElapsedTimer timer; timer.start();
        while (!predicate() && timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 25);
            QThread::msleep(10);
        }
        return predicate();
    }

    bool start()
    {
        say(QStringLiteral("Physical Sony SDK hardware exercise; log: %1").arg(log_.fileName()));
        camera_.discover();
        if (!waitFor([this] { return discoveryRevision_ > 0; }, 30000) || cameras_.size() != 1) {
            say(QStringLiteral("Expected exactly one Sony camera; found %1. Connect one camera and retry.").arg(cameras_.size()));
            return false;
        }
        cameraId_ = cameras_.first().id;
        say(QStringLiteral("Selected: %1; stable ID: %2").arg(cameras_.first().name, cameraId_));
        camera_.connectCamera(cameraId_);
        if (!waitFor([this] { return connected_ && properties_.contains(QStringLiteral("storageDestination")) &&
                                      properties_.contains(QStringLiteral("physicalStorageDestination")) &&
                                      properties_.contains(QStringLiteral("fileType")) && properties_.contains(QStringLiteral("shutter")); }, 30000)) {
            say(QStringLiteral("Connection or required property readback timed out."));
            return false;
        }
        for (const auto &p : properties_)
            say(QStringLiteral("Initial setting %1 = %2; writable=%3; choices=%4")
                .arg(p.id, p.value, p.writable ? "yes" : "no", p.choices.join(QStringLiteral(", "))));
        return true;
    }

    bool change(const QString &id, const QString &value)
    {
        if (value.isEmpty()) return true;
        if (!properties_.contains(id)) { say(QStringLiteral("Required property %1 is unavailable.").arg(id)); return false; }
        const auto property = properties_.value(id);
        const bool configureVirtualCameraOnly = id == QLatin1String("storageDestination") &&
            value == QLatin1String("Camera only") &&
            properties_.value(QStringLiteral("physicalStorageDestination")).value != QLatin1String("Computer + Camera");
        if (property.value == value && !configureVirtualCameraOnly) return true;
        if (!property.writable || !property.choices.contains(value)) {
            say(QStringLiteral("Cannot select %1 = %2; camera reports %3 (choices: %4).")
                .arg(id, value, property.value, property.choices.join(QStringLiteral(", "))));
            return false;
        }
        const QString restoreId = id == QLatin1String("storageDestination")
            ? QStringLiteral("physicalStorageDestination") : id;
        if (!original_.contains(restoreId)) {
            if (!properties_.contains(restoreId)) { say(QStringLiteral("Cannot preserve original %1.").arg(restoreId)); return false; }
            original_.insert(restoreId, properties_.value(restoreId).value); restoreOrder_.prepend(restoreId);
        }
        lastError_.clear();
        say(QStringLiteral("Request %1 = %2").arg(id, value));
        camera_.setProperty(id, value);
        if (!waitFor([this, &id, &value, configureVirtualCameraOnly] { return !connected_ || !lastError_.isEmpty() ||
                    (properties_.contains(id) && properties_.value(id).value == value &&
                     (!configureVirtualCameraOnly || properties_.value(QStringLiteral("physicalStorageDestination")).value == QLatin1String("Computer + Camera"))); }, 15000) ||
            !connected_ || !lastError_.isEmpty() || properties_.value(id).value != value ||
            (configureVirtualCameraOnly && properties_.value(QStringLiteral("physicalStorageDestination")).value != QLatin1String("Computer + Camera"))) {
            say(QStringLiteral("Property readback did not confirm %1 = %2.").arg(id, value)); return false;
        }
        say(QStringLiteral("Confirmed %1 = %2").arg(id, value));
        return true;
    }

    bool reconnect()
    {
        say(QStringLiteral("Intentional software disconnect for continuity test."));
        camera_.disconnectCamera();
        if (!waitFor([this] { return !connected_; }, 20000)) { say(QStringLiteral("Disconnect timed out.")); return false; }
        camera_.discover();
        const int previous = discoveryRevision_;
        if (!waitFor([this, previous] { return discoveryRevision_ > previous; }, 30000)) return false;
        bool same = false;
        for (const auto &entry : cameras_) if (entry.id == cameraId_) same = true;
        if (!same) { say(QStringLiteral("Previously selected camera was not rediscovered.")); return false; }
        camera_.connectCamera(cameraId_);
        if (!waitFor([this] { return connected_ && properties_.contains(QStringLiteral("shutter")) &&
                                      properties_.contains(QStringLiteral("storageDestination")); }, 30000)) {
            say(QStringLiteral("Reconnect timed out.")); return false;
        }
        say(QStringLiteral("Reconnected to the same SDK device ID."));
        return true;
    }

    bool shutterIsShort(int bulbSeconds)
    {
        const QString text = properties_.value(QStringLiteral("shutter")).value;
        if (text == QLatin1String("BULB")) return bulbSeconds >= 1 && bulbSeconds <= 5;
        QString s = text; s.remove(QStringLiteral(" s"));
        bool ok = false; double seconds = 0;
        if (s.contains('/')) {
            const auto parts = s.split('/'); bool a = false, b = false;
            if (parts.size() == 2) {
                const double numerator = parts.at(0).toDouble(&a), denominator = parts.at(1).toDouble(&b);
                if (a && b && denominator > 0) { seconds = numerator / denominator; ok = true; }
            }
        } else seconds = s.toDouble(&ok);
        if (!ok || seconds <= 0 || seconds > 5) {
            say(QStringLiteral("Refusing unknown or longer-than-five-second shutter setting: %1.").arg(text));
            return false;
        }
        return true;
    }

    bool capture(int number, int total, int bulbSeconds, const QString &destination)
    {
        if (!shutterIsShort(bulbSeconds)) { say(QStringLiteral("Select a shutter of at most 5 seconds, or pass --bulb-seconds 1..5.")); return false; }
        // The budget is committed before issuing the request, so failures and
        // crashes are conservatively counted against the physical shot limit.
        const QString budgetPath = QDir(root_).filePath(QStringLiteral(".astrosony-hardware-capture-budget"));
        int used = 0;
        if (QFile::exists(budgetPath)) {
            QFile input(budgetPath);
            if (!input.open(QIODevice::ReadOnly)) { say(QStringLiteral("Cannot read capture budget.")); return false; }
            bool ok = false; used = QString::fromLatin1(input.readAll()).trimmed().toInt(&ok);
            if (!ok || used < 0) { say(QStringLiteral("Invalid capture budget; refusing to capture.")); return false; }
        }
        if (used >= 30) { say(QStringLiteral("The 30-shot session budget is exhausted.")); return false; }
        QSaveFile output(budgetPath);
        if (!output.open(QIODevice::WriteOnly) || output.write(QByteArray::number(used + 1) + '\n') < 0 || !output.commit()) {
            say(QStringLiteral("Cannot safely update capture budget.")); return false;
        }
        const int revision = outcomeRevision_, transfersBefore = transfers_.size();
        lastError_.clear();
        say(QStringLiteral("Starting shot %1/%2; session budget %3/30.").arg(number).arg(total).arg(used + 1));
        camera_.captureToDirectory(root_, bulbSeconds);
        if (!waitFor([this, revision] { return outcomeRevision_ != revision || !connected_; }, 120000)) {
            say(QStringLiteral("Capture timed out; requesting cancellation and preserving recoverable files."));
            camera_.cancelCapture();
            waitFor([this, revision] { return outcomeRevision_ != revision || !connected_; }, 15000);
            return false;
        }
        if (!connected_ || outcomeRevision_ == revision || !outcome_) {
            say(QStringLiteral("Capture failed or outcome was unknown: %1").arg(lastError_)); return false;
        }
        if (destination != QLatin1String("Camera only")) {
            if (transfers_.size() == transfersBefore) { say(QStringLiteral("Backend reported completion without a computer transfer.")); return false; }
            for (int i = transfersBefore; i < transfers_.size(); ++i)
                if (!QFileInfo(transfers_.at(i)).isFile() || QFileInfo(transfers_.at(i)).size() == 0) {
                    say(QStringLiteral("Transferred file missing or empty: %1").arg(transfers_.at(i))); return false;
                }
        } else if (transfers_.size() != transfersBefore) {
            say(QStringLiteral("Camera-only unexpectedly published a permanent computer file.")); return false;
        }
        say(QStringLiteral("Shot reported complete. Check card contents independently after the run."));
        return true;
    }

    bool restore()
    {
        bool ok = true;
        for (const auto &id : restoreOrder_) {
            if (!connected_) { say(QStringLiteral("Cannot restore %1: camera is disconnected (original %2).").arg(id, original_.value(id))); ok = false; continue; }
            if (!restoreProperty(id, original_.value(id))) { say(QStringLiteral("Restore %1 to %2 manually.").arg(id, original_.value(id))); ok = false; }
        }
        return ok;
    }

    bool restoreProperty(const QString &id, const QString &value)
    {
        say(QStringLiteral("Restoring %1 = %2; waiting up to 30 seconds for camera readiness.").arg(id, value));
        QElapsedTimer deadline; deadline.start();
        while (connected_ && deadline.elapsed() < 30000) {
            if (properties_.contains(id) && properties_.value(id).value == value) {
                say(QStringLiteral("Restored %1 = %2 by camera readback.").arg(id, value));
                return true;
            }
            // The backend checks writability and supported choices immediately
            // before any SDK write. A request while unavailable performs a
            // property refresh; retry as recording and card activity settle.
            lastError_.clear();
            camera_.setProperty(id, value);
            waitFor([this, &id, &value] {
                return !connected_ || (properties_.contains(id) && properties_.value(id).value == value);
            }, 2000);
        }
        say(QStringLiteral("Could not confirm restoration of %1 = %2.").arg(id, value));
        return false;
    }

    bool sequence(int frames, int delayMs, int bulbSeconds, const QString &destination, int reconnectAfter)
    {
        // Exercise the same sequencer as the GUI, including its post-transfer
        // interval. Keep capture requests outside its signal stack because this
        // command-line utility uses bounded nested event processing.
        CaptureSequence sequence;
        bool requested = false, finished = false, completed = false;
        connect(&sequence, &CaptureSequence::captureRequested, this, [&requested] { requested = true; });
        connect(&sequence, &CaptureSequence::finished, this, [this, &finished, &completed](bool ok, const QString &reason) {
            finished = true; completed = ok; say(QStringLiteral("Sequence: ") + reason);
        });
        if (!sequence.start(frames, delayMs, 0)) return false;
        for (int i = 1; i <= frames && !finished; ++i) {
            if (!waitFor([&] { return requested || finished; }, delayMs + 5000) || finished) {
                sequence.interrupted(); return false;
            }
            requested = false;
            bool ok = capture(i, frames, bulbSeconds, destination);
            if (ok && i == reconnectAfter) ok = reconnect();
            sequence.captureResult(ok);
            if (!ok) return false;
        }
        return finished && completed;
    }

    void shutdown()
    {
        camera_.beginShutdown();
        if (!waitFor([this] { return shutdownFinished_ || shutdownDeferred_; }, 25000))
            say(QStringLiteral("SDK shutdown did not complete within the timeout."));
        else if (shutdownDeferred_) say(QStringLiteral("SDK shutdown deferred; resources retained until process exit."));
    }

private:
    QString root_, cameraId_, lastError_;
    QFile log_;
    SonyCamera camera_;
    QList<CameraInfo> cameras_;
    QMap<QString, CameraProperty> properties_;
    QMap<QString, QString> original_;
    QStringList restoreOrder_, transfers_;
    int discoveryRevision_ = 0, outcomeRevision_ = 0;
    bool connected_ = false, outcome_ = false, shutdownFinished_ = false, shutdownDeferred_ = false;
};
}

int main(int argc, char **argv)
{
    QCoreApplication application(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("astrosony_hardware_test"));
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Opt-in real Sony SDK exercise; never included in CTest."));
    parser.addHelpOption();
    parser.addOption({QStringLiteral("acknowledge-physical-camera"), QStringLiteral("Explicitly allow connection and requested physical captures.")});
    parser.addOption({QStringLiteral("directory"), QStringLiteral("Dedicated hardware-test directory, used for output, logs and the persistent 30-shot budget."), QStringLiteral("path")});
    parser.addOption({QStringLiteral("frames"), QStringLiteral("Exposures to request, 0 to 5 (default 0)."), QStringLiteral("count"), QStringLiteral("0")});
    parser.addOption({QStringLiteral("destination"), QStringLiteral("Save mode: computer, camera or both. Required for captures."), QStringLiteral("mode")});
    parser.addOption({QStringLiteral("format"), QStringLiteral("Optional camera format: RAW or JPEG."), QStringLiteral("format")});
    parser.addOption({QStringLiteral("shutter"), QStringLiteral("Optional supported camera shutter setting, for example 1/125 or BULB."), QStringLiteral("value")});
    parser.addOption({QStringLiteral("bulb-seconds"), QStringLiteral("BULB duration in seconds (1 to 5 only)."), QStringLiteral("seconds"), QStringLiteral("0")});
    parser.addOption({QStringLiteral("interval-ms"), QStringLiteral("Delay after each completed frame, 0 to 60000 ms (default 1000)."), QStringLiteral("milliseconds"), QStringLiteral("1000")});
    parser.addOption({QStringLiteral("reconnect-after"), QStringLiteral("Intentionally disconnect/reconnect after this frame."), QStringLiteral("frame"), QStringLiteral("0")});
    parser.addOption({QStringLiteral("restore-physical-destination"), QStringLiteral("Restore the camera's physical destination without capturing: computer, camera or both."), QStringLiteral("mode")});
    parser.process(application);
    if (!parser.isSet(QStringLiteral("acknowledge-physical-camera")) || !parser.isSet(QStringLiteral("directory"))) {
        QTextStream(stderr) << "Both --acknowledge-physical-camera and --directory are required; no camera was contacted.\n";
        return 2;
    }
    bool countOk, bulbOk, delayOk, reconnectOk;
    const int frames = parser.value(QStringLiteral("frames")).toInt(&countOk);
    const int bulb = parser.value(QStringLiteral("bulb-seconds")).toInt(&bulbOk);
    const int delay = parser.value(QStringLiteral("interval-ms")).toInt(&delayOk);
    const int reconnect = parser.value(QStringLiteral("reconnect-after")).toInt(&reconnectOk);
    const QString mode = parser.value(QStringLiteral("destination"));
    const QMap<QString, QString> modes{{QStringLiteral("camera"), QStringLiteral("Camera only")},
                                      {QStringLiteral("computer"), QStringLiteral("Computer only")},
                                      {QStringLiteral("both"), QStringLiteral("Computer + Camera")}};
    const QString format = parser.value(QStringLiteral("format")).toUpper();
    const QString restoreDestination = parser.value(QStringLiteral("restore-physical-destination"));
    if (!countOk || frames < 0 || frames > 5 || !bulbOk || bulb < 0 || bulb > 5 || !delayOk || delay < 0 || delay > 60000 ||
        !reconnectOk || reconnect < 0 || (reconnect && (reconnect >= frames)) || (frames && !modes.contains(mode)) ||
        (!format.isEmpty() && format != QLatin1String("RAW") && format != QLatin1String("JPEG")) ||
        (!restoreDestination.isEmpty() && (!modes.contains(restoreDestination) || frames || parser.isSet(QStringLiteral("destination")) ||
                                           !format.isEmpty() || parser.isSet(QStringLiteral("shutter"))))) {
        QTextStream(stderr) << "Invalid arguments; see --help. No camera was contacted.\n"; return 2;
    }
    const QString dir = QFileInfo(parser.value(QStringLiteral("directory"))).absoluteFilePath();
    if (!QDir().mkpath(dir)) { QTextStream(stderr) << "Cannot create dedicated test directory.\n"; return 2; }
    QLockFile lock(QDir(dir).filePath(QStringLiteral(".astrosony-hardware-test.lock")));
    if (!lock.tryLock()) { QTextStream(stderr) << "Another hardware test owns this directory.\n"; return 2; }
    HardwareRun run(dir);
    bool success = run.start();
    if (success && !restoreDestination.isEmpty())
        success = run.restoreProperty(QStringLiteral("physicalStorageDestination"), modes.value(restoreDestination));
    if (success && frames) success = run.change(QStringLiteral("storageDestination"), modes.value(mode));
    if (success && frames && !format.isEmpty()) success = run.change(QStringLiteral("fileType"), format);
    if (success && frames && parser.isSet(QStringLiteral("shutter"))) success = run.change(QStringLiteral("shutter"), parser.value(QStringLiteral("shutter")));
    if (success && frames) success = run.sequence(frames, delay, bulb, modes.value(mode), reconnect);
    if (!run.restore()) success = false;
    run.shutdown();
    run.say(success ? QStringLiteral("Hardware exercise finished.") : QStringLiteral("Hardware exercise failed; inspect the diagnostic log."));
    return success ? 0 : 1;
}
