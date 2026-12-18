#include <defaultdevice.h>
#include <indidevapi.h>
#include <indidriver.h>
#include <indipropertytext.h>

#include "core/sonycamera.h"
#include "fits.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrentRun>
#include <csignal>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <memory>

namespace AstroSony::Indi {
namespace {
volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

// libindidriver owns stdin, the event loop and stdout. Dispatch queued Qt
// callbacks on that same thread. Neither SDK nor decoder threads touch INDI.
void pump(void *)
{
    QCoreApplication::processEvents();
    if (stopping) std::exit(0);
    IEAddTimer(20, pump, nullptr);
}

struct Menu {
    ISwitchVectorProperty property{};
    QList<ISwitch> switches;
    QStringList choices;
    bool defined = false;

    QString selected(const char *key) const
    {
        for (int i = 0; i < switches.size(); ++i)
            if (!std::strcmp(switches[i].name, key)) return choices[i];
        return {};
    }
};

double duration(const QString &shutter)
{
    if (shutter.endsWith(" s")) return shutter.chopped(2).toDouble();
    const auto parts = shutter.split('/');
    if (parts.size() != 2 || parts.last().toDouble() <= 0) return 0;
    return parts.first().toDouble() / parts.last().toDouble();
}

class Driver;
extern std::unique_ptr<Driver> driver;

// We implement the CCD wire properties and exposure lifecycle directly.
// Astroberry's 2.2.1 and 2.2.5 share a SONAME but have incompatible CCD
// layouts. Keep all camera vectors here, including the Bayer descriptor.
class Driver final : public INDI::DefaultDevice {
public:
    const char *getDefaultName() override { return "AstroSony"; }

    bool initProperties() override
    {
        app = std::make_unique<QCoreApplication>(argc, argv);
        // The INDI loop calls exit() on EOF. Destroy our worker and application
        // before Qt's global teardown handlers registered during construction.
        std::atexit([] { driver.reset(); });
        std::signal(SIGINT, stop);
        std::signal(SIGTERM, stop);
        std::signal(SIGPIPE, SIG_IGN);
        IEAddTimer(20, pump, nullptr);
        setVersion(0, 2);
        setDriverInterface(CCD_INTERFACE);
        if (!DefaultDevice::initProperties()) return false;
        camera = std::make_unique<SonyCamera>();
        wireCamera();
        const char *dev = getDeviceName();
        bayer[0].fill("CFA_OFFSET_X", "X Offset", "0");
        bayer[1].fill("CFA_OFFSET_Y", "Y Offset", "0");
        bayer[2].fill("CFA_TYPE", "Filter", "RGGB");
        bayer.fill(dev, "CCD_CFA", "Bayer Info", "Image Info", IP_RO, 60, IPS_OK);
        IUFillNumber(&seconds, "CCD_EXPOSURE_VALUE", "Duration (s)", "%.6f", 0.000125, 86400, 0, 1);
        IUFillNumberVector(&exposure, &seconds, 1, dev, "CCD_EXPOSURE", "Expose", "Main Control", IP_RW, 0, IPS_IDLE);
        IUFillSwitch(&abortButton, "ABORT", "Abort", ISS_OFF);
        IUFillSwitchVector(&abortVector, &abortButton, 1, dev, "CCD_ABORT_EXPOSURE", "Abort", "Main Control", IP_RW, ISR_ATMOST1, 0, IPS_IDLE);
        IUFillBLOB(&blob, "CCD1", "Image", ".fits");
        IUFillBLOBVector(&images, &blob, 1, dev, "CCD1", "Image Data", "Image Info", IP_RO, 0, IPS_IDLE);
        IUFillSwitch(&fits, "FORMAT_FITS", "FITS", ISS_ON);
        IUFillSwitchVector(&transfer, &fits, 1, dev, "CCD_TRANSFER_FORMAT", "Encode", "Image Settings", IP_RO, ISR_1OFMANY, 0, IPS_OK);
        IUFillSwitch(&types[0], "FRAME_LIGHT", "Light", ISS_ON);
        IUFillSwitch(&types[1], "FRAME_BIAS", "Bias", ISS_OFF);
        IUFillSwitch(&types[2], "FRAME_DARK", "Dark", ISS_OFF);
        IUFillSwitch(&types[3], "FRAME_FLAT", "Flat", ISS_OFF);
        IUFillSwitchVector(&frameType, types, 4, dev, "CCD_FRAME_TYPE", "Type", "Image Settings", IP_RW, ISR_1OFMANY, 0, IPS_OK);
        return true;
    }

    void ISGetProperties(const char *device) override
    {
        if (!device || !std::strcmp(device, getDefaultName()))
            DefaultDevice::ISGetProperties(device);
    }

    // Publish only what this backend actually supports. In particular, skip
    // generic CCD rapid guiding, local upload, streaming and exposure loops.
    bool updateProperties() override
    {
        if (online) {
            exposure.s = abortVector.s = images.s = IPS_IDLE;
            publish(images);
            publish(transfer);
            publish(frameType);
            publish(abortVector);
            publish(exposure);
        } else {
            for (auto name : {"CCD_EXPOSURE","CCD_ABORT_EXPOSURE","CCD1","CCD_TRANSFER_FORMAT","CCD_FRAME_TYPE"})
                deleteProperty(name);
            if (iso.defined) deleteProperty("CCD_ISO");
            if (format.defined) deleteProperty("CCD_CAPTURE_FORMAT");
            if (geometry) {
                deleteProperty("CCD_FRAME");
                deleteProperty("CCD_INFO");
                if (rawGeometry) deleteProperty("CCD_CFA");
            }
            geometry = iso.defined = format.defined = false;
        }
        return true;
    }

    bool ISNewSwitch(const char *dev, const char *name, ISState *states, char *names[], int n) override
    {
        if (!dev || std::strcmp(dev, getDeviceName())) return false;
        const auto key = IUFindOnSwitchName(states, names, n);
        if (!key) return false;
        const QByteArray property(name);
        if (property == "CONNECTION") {
            if (!std::strcmp(key, "DISCONNECT")) {
                if (disconnecting) return true;
                const bool canRestore = online && stage == Idle && pending.isEmpty() &&
                    !restore.isEmpty() && settings.value(destination).value == appliedDestination;
                wanted = searching = false;
                disconnecting = true;
                setConnected(online, IPS_BUSY, "Disconnecting");
                if (stage == Capturing) camera->cancelCapture();
                if (stage != Idle) finish(IPS_IDLE, "Disconnected. Exposure discarded.");
                if (canRestore) {
                    write(destination, restore);
                } else camera->disconnectCamera();
            } else if (!std::strcmp(key, "CONNECT") && !wanted && !online && !disconnecting && pending.isEmpty()) {
                wanted = true;
                searching = true;
                setConnected(false, IPS_BUSY, "Searching for Sony USB camera");
                camera->discover();
            } else if (online && wanted) setConnected(true);
            return true;
        }
        if (!online || !wanted) return false;
        if (property == "CCD_ABORT_EXPOSURE") return AbortExposure();
        if (stage != Idle || !pending.isEmpty()) {
            message("Wait for the current operation to finish.");
            return false;
        }
        if (property == "CCD_FRAME_TYPE") {
            if (IUUpdateSwitch(&frameType, states, names, n)) return false;
            IDSetSwitch(&frameType, nullptr);
            return true;
        }
        if (property == "CCD_CAPTURE_FORMAT" || property == "CCD_ISO") {
            auto &menu = property == "CCD_ISO" ? iso : format;
            auto value = menu.selected(key);
            if (!menu.defined || value.isEmpty() || menu.property.p != IP_RW) return false;
            menu.property.s = IPS_BUSY;
            IDSetSwitch(&menu.property, nullptr);
            write(&menu == &iso ? "iso" : "fileType", value);
            return true;
        }
        return false;
    }

    bool ISNewNumber(const char *dev, const char *name, double values[], char *names[], int n) override
    {
        if (!dev || std::strcmp(dev, getDeviceName()) || std::strcmp(name, "CCD_EXPOSURE") ||
            n != 1 || std::strcmp(names[0], "CCD_EXPOSURE_VALUE") || !online || !wanted) return false;
        if (stage != Idle) {
            message("An exposure is already pending.");
            return false;
        }
        return StartExposure(float(values[0]));
    }

    bool ISNewText(const char *, const char *, char *[], char *[], int) override { return false; }
    bool ISSnoopDevice(XMLEle *) override { return false; }

private:
    enum Stage { Idle, WaitingForSettings, Preparing, Capturing, Encoding, Cancelling };
    Stage stage = Idle;
    int argc = 1;
    char program[16] = "indi_astrosony";
    char *argv[2] = {program, nullptr};
    std::unique_ptr<QCoreApplication> app;
    std::unique_ptr<SonyCamera> camera;
    QFutureWatcher<Image> decoding;
    QTimer deadline, progress;
    QElapsedTimer started;
    bool online = false, wanted = false, searching = false, reconnecting = false;
    bool disconnecting = false, triedDestination = false, triedShutter = false;
    bool geometry = false, rawGeometry = false;
    const QString destination = "physicalStorageDestination";
    QString pending, requested, restore, appliedDestination, targetShutter;
    QHash<QString, CameraProperty> settings;
    Exposure frame;
    INumber seconds{}, info[6]{}, area[4]{};
    INumberVectorProperty exposure{}, chip{}, window{};
    ISwitch abortButton{}, fits{}, types[4]{};
    ISwitchVectorProperty abortVector{}, transfer{}, frameType{};
    IBLOB blob{};
    IBLOBVectorProperty images{};
    INDI::PropertyText bayer{3};
    Menu iso, format;

    void message(const QString &text) { IDMessage(getDeviceName(), "%s", qPrintable(text)); }

    // Both ABIs support non-owning property views. INDI 2 deprecates the
    // pointer overloads of defineProperty.
    template<typename Vector>
    void publish(Vector &vector)
    {
        INDI::Property property(&vector);
        defineProperty(property);
    }

    void wireCamera()
    {
        auto *c = camera.get();
        QObject::connect(c, &SonyCamera::camerasDiscovered, c, [this](const QList<CameraInfo> &devices) {
            if (!wanted || !searching) return;
            searching = false;
            if (devices.size() != 1 || devices.first().simulated || devices.first().name != "ILCE-7M4 (Sony USB)") {
                wanted = false;
                setConnected(false, IPS_ALERT, "Connect exactly one ILCE-7M4 via USB PC Remote. Check permissions and close other camera clients.");
                return;
            }
            camera->connectCamera(devices.first().id);
        });
        QObject::connect(c, &SonyCamera::reconnectionChanged, c, [this](bool active) { reconnecting = active; });
        QObject::connect(c, &SonyCamera::operationBusyChanged, c, [this](bool busy) {
            if (!busy && disconnecting && !online) {
                disconnecting = false;
                setConnected(false, IPS_IDLE);
            }
        });
        QObject::connect(c, &SonyCamera::connectionChanged, c, [this](bool connected) {
            if (connected && !wanted) { camera->disconnectCamera(); return; }
            if (!connected) {
                if (stage != Idle) finish(IPS_ALERT, "Camera disconnected. Exposure will not restart.");
                clearWrite();
                settings.clear();
                if (!reconnecting) { wanted = false; restore.clear(); }
            }
            online = connected;
            setConnected(online, online ? IPS_OK : reconnecting ? IPS_BUSY : IPS_IDLE,
                         online ? "Sony ILCE-7M4 connected" : reconnecting ? "Waiting for the same camera" : "Disconnected");
            updateProperties();
        });
        QObject::connect(c, &SonyCamera::propertiesChanged, c, [this](const QList<CameraProperty> &properties) {
            if (!online || properties.isEmpty()) return;
            settings.clear();
            for (const auto &p : properties) settings.insert(p.id, p);
            const bool confirmed = !pending.isEmpty() && settings.value(pending).value == requested;
            if (confirmed) clearWrite();
            if (!wanted) {
                if (confirmed) camera->disconnectCamera();
                return;
            }
            updateBounds();
            updateMenu(iso, "iso", "CCD_ISO", "ISO");
            updateMenu(format, "fileType", "CCD_CAPTURE_FORMAT", "Format");
            const auto value = settings.value("fileType").value;
            if (value == "RAW" || value == "JPEG") describeChip(value == "RAW");
            if (confirmed && stage == WaitingForSettings) StartExposure(float(seconds.value));
            else if (confirmed && stage == Preparing) prepare();
        });
        QObject::connect(c, &SonyCamera::errorOccurred, c, [this](const QString &error) {
            message(error);
            if (!online && !reconnecting && wanted) {
                searching = wanted = false;
                setConnected(false, IPS_ALERT, qPrintable(error));
            }
            if (!pending.isEmpty()) writeFailed(error);
        });
        deadline.setSingleShot(true);
        QObject::connect(&deadline, &QTimer::timeout, c, [this] { writeFailed("Camera setting readback timed out."); });
        QObject::connect(c, &SonyCamera::shutterRequested, c, [this](qint64 stamp) {
            if (stage != Capturing) return;
            frame.startUtcMs = stamp;
            started.start();
            progress.start(250);
        });
        QObject::connect(&progress, &QTimer::timeout, c, [this] {
            seconds.value = std::max(0., frame.seconds - started.elapsed() / 1000.);
            IDSetNumber(&exposure, nullptr);
            if (seconds.value == 0) progress.stop();
        });
        QObject::connect(c, &SonyCamera::verifiedTransfer, c, [this](const QString &path) {
            if (stage == Capturing) frame.path = path;
        });
        QObject::connect(c, &SonyCamera::captureOutcome, c, [this](bool success) {
            if (stage == Cancelling) { finish(IPS_IDLE, "Cancelled. Camera result may be unknown."); return; }
            if (stage != Capturing) return;
            if (!success || frame.path.isEmpty() || !frame.startUtcMs) {
                finish(IPS_ALERT, "No confirmed exposure and transfer. Check camera status.");
                return;
            }
            progress.stop();
            stage = Encoding;
            decoding.setFuture(QtConcurrent::run(encode, frame));
        });
        QObject::connect(&decoding, &QFutureWatcher<Image>::finished, c, [this] {
            if (stage != Encoding) return;
            auto result = decoding.future().takeResult();
            if (!result.error.isEmpty()) {
                finish(IPS_ALERT, result.error + " Original retained at " + frame.path);
                return;
            }
            blob.blob = result.fits.data();
            blob.bloblen = blob.size = int(result.fits.size());
            images.s = IPS_OK;
            IDSetBLOB(&images, nullptr);
            blob.blob = nullptr;
            blob.bloblen = blob.size = 0;
            if (std::ferror(stdout)) {
                finish(IPS_ALERT, "INDI output failed. Temporary original retained.");
                return;
            }
            if (!QFile::remove(frame.path)) message("Temporary transfer retained at " + frame.path);
            else QDir().rmdir(QFileInfo(frame.path).absolutePath());
            finish(IPS_OK, "FITS sent to INDI.");
        });
    }

    QStringList shutterOptions() const
    {
        const auto shutter = settings.value("shutter");
        QStringList options = shutter.writable ? shutter.choices : QStringList{};
        if (!shutter.value.isEmpty()) options.append(shutter.value);
        return options;
    }

    void updateBounds()
    {
        double low = 86400, high = 0;
        for (const auto &choice : shutterOptions()) {
            const double t = duration(choice);
            if (choice == "BULB") {
                low = std::min(low, 1.);
                high = 86400;
            } else if (t > 0) {
                low = std::min(low, t);
                high = std::max(high, t);
            }
        }
        if (high && (low != seconds.min || high != seconds.max)) {
            seconds.min = low;
            seconds.max = high;
            IUUpdateMinMax(&exposure);
        }
    }

    void describeChip(bool raw)
    {
        if (geometry && rawGeometry == raw) return;
        const int w = raw ? rawWidth : jpegWidth, h = raw ? rawHeight : jpegHeight;
        const char *names[] = {"CCD_MAX_X","CCD_MAX_Y","CCD_PIXEL_SIZE","CCD_PIXEL_SIZE_X","CCD_PIXEL_SIZE_Y","CCD_BITSPERPIXEL"};
        const double values[] = {double(w),double(h),pitch,pitch,pitch,raw ? 16. : 8.};
        for (int i = 0; i < 6; ++i)
            IUFillNumber(&info[i], names[i], names[i], "%.2f", 0, 16384, 0, values[i]);
        IUFillNumberVector(&chip, info, 6, getDeviceName(), "CCD_INFO", "Sensor", "Image Info", IP_RO, 0, IPS_OK);
        IUFillNumber(&area[0], "X", "Left", "%.f", 0, w, 0, 0);
        IUFillNumber(&area[1], "Y", "Top", "%.f", 0, h, 0, 0);
        IUFillNumber(&area[2], "WIDTH", "Width", "%.f", 1, w, 0, w);
        IUFillNumber(&area[3], "HEIGHT", "Height", "%.f", 1, h, 0, h);
        IUFillNumberVector(&window, area, 4, getDeviceName(), "CCD_FRAME", "Frame", "Image Settings", IP_RO, 0, IPS_OK);
        if (geometry) {
            IDSetNumber(&chip, nullptr);
            IUUpdateMinMax(&window);
            if (!raw) deleteProperty("CCD_CFA");
        } else {
            publish(chip);
            publish(window);
        }
        if (raw) defineProperty(bayer);
        rawGeometry = raw;
        geometry = true;
    }

    void updateMenu(Menu &m, const QString &id, const char *name, const char *label)
    {
        const auto p = settings.value(id);
        QStringList choices = p.writable ? p.choices : QStringList{p.value};
        choices.removeAll(QString());
        if (id == "fileType")
            choices.removeIf([](const QString &s) { return s != "RAW" && s != "JPEG"; });
        const auto permission = p.writable ? IP_RW : IP_RO;
        const bool redefine = !m.defined || choices != m.choices || permission != m.property.p;
        if (redefine && m.defined) { deleteProperty(name); m.defined = false; }
        if (choices.isEmpty()) return;
        if (redefine) {
            m.choices = choices;
            m.switches.resize(choices.size());
            for (int i = 0; i < choices.size(); ++i) {
                auto key = choices.at(i);
                IUFillSwitch(&m.switches[i], qPrintable(key.replace(' ', '_')), qPrintable(m.choices.at(i)), ISS_OFF);
            }
            IUFillSwitchVector(&m.property, m.switches.data(), m.switches.size(), getDeviceName(),
                               name, label, "Image Settings", permission, ISR_1OFMANY, 5, IPS_IDLE);
        }
        const int selected = m.choices.indexOf(p.value);
        const auto state = pending == id ? IPS_BUSY : selected < 0 ? IPS_ALERT : IPS_OK;
        if (!redefine && IUFindOnSwitchIndex(&m.property) == selected && state == m.property.s) return;
        IUResetSwitch(&m.property);
        if (selected >= 0) m.switches[selected].s = ISS_ON;
        m.property.s = state;
        if (redefine) { publish(m.property); m.defined = true; }
        else IDSetSwitch(&m.property, nullptr);
    }

    void clearWrite()
    {
        deadline.stop();
        pending.clear();
    }

    void write(const QString &id, const QString &value)
    {
        pending = id;
        requested = value;
        deadline.start(5500);
        camera->setProperty(id, value);
    }

    void writeFailed(const QString &reason)
    {
        Menu *menu = pending == "iso" ? &iso : pending == "fileType" ? &format : nullptr;
        clearWrite();
        if (!wanted) { message("Could not restore camera destination."); camera->disconnectCamera(); }
        if (menu && menu->defined) {
            menu->property.s = IPS_ALERT;
            IDSetSwitch(&menu->property, "%s", qPrintable(reason));
        }
        if (stage == Preparing || stage == WaitingForSettings) finish(IPS_ALERT, reason);
    }

    bool StartExposure(float value)
    {
        if (!std::isfinite(value) || value < float(seconds.min) || value > float(seconds.max) ||
            decoding.isRunning()) {
            finish(IPS_ALERT, "Invalid duration or camera still busy.");
            return false;
        }
        // Clients may send the exposure immediately after ISO or format.
        // Wait for that write's actual camera readback before taking a snapshot.
        if (!pending.isEmpty()) {
            stage = WaitingForSettings;
            seconds.value = value;
            exposure.s = IPS_BUSY;
            IDSetNumber(&exposure, nullptr);
            return true;
        }
        const auto type = settings.value("fileType").value;
        const auto mode = settings.value("exposure").value;
        if ((type != "RAW" && type != "JPEG") || (!mode.isEmpty() && mode != "Manual")) {
            finish(IPS_ALERT, "Select Manual (M) and full-size RAW or JPEG.");
            return false;
        }
        const auto options = shutterOptions();
        targetShutter.clear();
        for (const auto &s : options) {
            if (std::abs(duration(s) - value) <= value * 1e-5) { targetShutter = s; break; }
        }
        if (targetShutter.isEmpty() && value >= 1 && value == std::floor(value) && options.contains("BULB"))
            targetShutter = "BULB";
        if (targetShutter.isEmpty()) {
            finish(IPS_ALERT, "Use a supported shutter speed or whole BULB seconds in Manual mode.");
            return false;
        }
        frame = {};
        frame.seconds = value;
        frame.raw = type == "RAW";
        frame.type = QString::fromLatin1(IUFindOnSwitch(&frameType)->label);
        frame.iso = settings.value("iso").value.section(' ', 0, 0).toInt();
        stage = Preparing;
        triedDestination = triedShutter = false;
        seconds.value = value;
        exposure.s = IPS_BUSY;
        IDSetNumber(&exposure, nullptr);
        prepare();
        return stage != Idle;
    }

    void prepare()
    {
        const auto storage = settings.value(destination);
        const bool preferHost = storage.writable && storage.choices.contains("Computer only");
        if (storage.value != "Computer only" && (storage.value != "Computer + Camera" || preferHost)) {
            if (triedDestination || !storage.writable ||
                (storage.value != "Camera only" && storage.value != "Computer + Camera") ||
                (!storage.choices.contains("Computer only") && !storage.choices.contains("Computer + Camera"))) {
                finish(IPS_ALERT, "Enable PC Remote computer transfer on the camera.");
                return;
            }
            triedDestination = true;
            restore = storage.value;
            appliedDestination = storage.choices.contains("Computer only") ? "Computer only" : "Computer + Camera";
            write(destination, appliedDestination);
        } else if (settings.value("shutter").value != targetShutter) {
            if (triedShutter) {
                finish(IPS_ALERT, "Camera shutter changed during capture setup.");
                return;
            }
            triedShutter = true;
            write("shutter", targetShutter);
        } else {
            stage = Capturing;
            camera->captureForClient(targetShutter, frame.raw ? "RAW" : "JPEG",
                                     targetShutter == "BULB" ? int(frame.seconds) : 0);
        }
    }

    bool AbortExposure()
    {
        if (stage == Capturing) {
            stage = Cancelling;
            progress.stop();
            abortVector.s = IPS_BUSY;
            IDSetSwitch(&abortVector, nullptr);
            camera->cancelCapture();
        } else if (stage != Cancelling) finish(IPS_IDLE, "Cancelled.");
        return true;
    }

    void finish(IPState state, const QString &note)
    {
        progress.stop();
        started.invalidate();
        stage = Idle;
        seconds.value = 0;
        exposure.s = state;
        IDSetNumber(&exposure, "%s", qPrintable(note));
        if (abortVector.s == IPS_BUSY || state == IPS_IDLE) {
            abortVector.s = IPS_OK;
            IDSetSwitch(&abortVector, nullptr);
        }
    }
};

// The library supplies main() and dispatches INDI requests to this device.
std::unique_ptr<Driver> driver = std::make_unique<Driver>();
} // namespace
} // namespace AstroSony::Indi
