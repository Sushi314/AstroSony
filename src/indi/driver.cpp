#include <defaultdevice.h>
#include <indidevapi.h>
#include <indidriver.h>
#include <indipropertytext.h>

#include "core/sonycamera.h"
#include "fits.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QStandardPaths>
#include <QTimer>
#include <QtConcurrentRun>
#include <csignal>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <exception>
#include <iterator>
#include <memory>

namespace AstroSony::Indi {
namespace {
constexpr struct {
    const char *key;
    CaptureFrameType type;
} frameOptions[] = {
    {"FRAME_LIGHT", CaptureFrameType::Light},
    {"FRAME_BIAS", CaptureFrameType::Bias},
    {"FRAME_DARK", CaptureFrameType::Dark},
    {"FRAME_FLAT", CaptureFrameType::Flat}
};
constexpr int frameCount = int(std::size(frameOptions));

volatile std::sig_atomic_t stopping = 0;
void stop(int) { stopping = 1; }

// The driver object is registered before libindidriver enters main(). Create
// Qt objects only on the first getProperties, in application lifetime order.
struct QtContext {
    int argc = 1;
    char program[16] = "indi_astrosony";
    char *argv[2] = {program, nullptr};
    QCoreApplication app{argc, argv};
    QFutureWatcher<Image> decoding;
    QTimer deadline, progress, connectionDeadline;
    QFile log;

    QtContext()
    {
        QCoreApplication::setApplicationName("indi_astrosony");
        const auto dir = QStandardPaths::writableLocation(QStandardPaths::StateLocation);
        if (!dir.isEmpty() && QDir().mkpath(dir)) log.setFileName(dir + "/driver.log");
        QFile exe(QCoreApplication::applicationFilePath());
        QCryptographicHash hash(QCryptographicHash::Sha256);
        const auto build = exe.open(QIODevice::ReadOnly) && hash.addData(&exe)
            ? hash.result().toHex().left(12) : QByteArray("unknown");
        trace(QString("Driver build SHA256=%1 Qt=%2 pid=%3. INDI owns the event loop.")
              .arg(QString::fromLatin1(build), qVersion()).arg(QCoreApplication::applicationPid()));
        if (!log.isOpen()) std::fprintf(stderr, "[AstroSony] File logging unavailable. Using stderr.\n");
    }

    // INDI owns stdout. Flush each diagnostic so the last checkpoint survives
    // a crash, including when Ekos launches the driver without a terminal.
    void trace(QString text)
    {
        const auto line = (QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)
            + " [AstroSony] " + text.replace('\n', ' ').replace('\r', ' ') + '\n').toUtf8();
        std::fwrite(line.constData(), 1, line.size(), stderr);
        std::fflush(stderr);
        if (log.fileName().isEmpty()) return;
        if (log.size() >= 1024 * 1024) {
            log.close();
            const auto previous = log.fileName() + ".1";
            QFile::remove(previous);
            QFile::rename(log.fileName(), previous);
        }
        if (!log.isOpen() && !log.open(QIODevice::WriteOnly | QIODevice::Append,
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner)) return;
        log.write(line);
        log.flush();
    }
};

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
        qt = std::make_unique<QtContext>();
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
        qt->trace(QString("Registered device '%1'. Sony worker created.").arg(dev));
        QTimer::singleShot(0, camera.get(), [this] { qt->trace("Qt event dispatch active."); });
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
        for (int i = 0; i < frameCount; ++i) {
            const auto &option = frameOptions[i];
            IUFillSwitch(&types[i], option.key, frameTypeSuffix(option.type).toLatin1().constData(),
                         option.type == CaptureFrameType::Light ? ISS_ON : ISS_OFF);
        }
        IUFillSwitchVector(&frameType, types, frameCount, dev, "CCD_FRAME_TYPE", "Type", "Image Settings", IP_RW, ISR_1OFMANY, 0, IPS_OK);
        return true;
    }

    void ISGetProperties(const char *device) override
    {
        const auto *expected = qt ? getDeviceName() : getDefaultName();
        if (!device || !std::strcmp(device, expected))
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
        if (!camera || !dev || std::strcmp(dev, getDeviceName())) return false;
        const auto key = IUFindOnSwitchName(states, names, n);
        const QByteArray property(name);
        if (property == "CONNECTION") {
            qt->trace(QString("CONNECTION request %1 (online=%2 wanted=%3 searching=%4 retrying=%5 disconnecting=%6)")
                .arg(key ? key : "no active switch").arg(online).arg(wanted).arg(searching).arg(reconnecting).arg(disconnecting));
            if (!key || (std::strcmp(key, "CONNECT") && std::strcmp(key, "DISCONNECT"))) {
                message("Select CONNECT=On or DISCONNECT=On.");
                return false;
            }
            if (!std::strcmp(key, "DISCONNECT")) {
                if (disconnecting) return true;
                const bool canRestore = online && stage == Idle && pending.isEmpty() &&
                    !restore.isEmpty() && settings.value(destination).value == appliedDestination;
                wanted = searching = false;
                disconnecting = true;
                qt->connectionDeadline.stop();
                reportConnection(IPS_BUSY, "Disconnecting");
                if (stage == Capturing) camera->cancelCapture();
                if (stage != Idle) finish(IPS_IDLE, "Disconnected. Exposure discarded.");
                if (canRestore) {
                    write(destination, restore);
                } else camera->disconnectCamera();
            } else if (awaitingCleanup) {
                reportConnection(IPS_ALERT, "Still waiting for Sony SDK cleanup. Restart the driver if it remains busy.");
            } else if (!wanted && !online && !disconnecting && pending.isEmpty()) {
                wanted = true;
                searching = true;
                reportConnection(IPS_BUSY, "Searching for Sony USB camera");
                qt->connectionDeadline.start(25000);
                qt->trace("Queueing Sony discovery on the SDK worker.");
                camera->discover();
            } else if (online && wanted) reportConnection(IPS_OK, "Sony ILCE-7M4 already connected");
            else qt->trace("Connection operation already pending. No duplicate SDK request.");
            return true;
        }
        if (!key || !online || !wanted) return false;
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
    std::unique_ptr<QtContext> qt;
    std::unique_ptr<SonyCamera> camera;
    QElapsedTimer started;
    bool online = false, wanted = false, searching = false, reconnecting = false;
    bool awaitingCleanup = false;
    bool disconnecting = false, triedDestination = false, triedShutter = false;
    bool geometry = false, rawGeometry = false;
    const QString destination = "physicalStorageDestination";
    QString pending, requested, restore, appliedDestination, targetShutter;
    QHash<QString, CameraProperty> settings;
    Exposure frame;
    INumber seconds{}, info[6]{}, area[4]{};
    INumberVectorProperty exposure{}, chip{}, window{};
    ISwitch abortButton{}, fits{}, types[frameCount]{};
    ISwitchVectorProperty abortVector{}, transfer{}, frameType{};
    IBLOB blob{};
    IBLOBVectorProperty images{};
    INDI::PropertyText bayer{3};
    Menu iso, format;

    void message(const QString &text)
    {
        qt->trace(text);
        IDMessage(getDeviceName(), "%s", qPrintable(text));
    }

    void reportConnection(IPState state, const QString &reason)
    {
        qt->trace(QString("CONNECTION %1 CONNECT=%2. %3")
            .arg(pstateStr(state), online ? "On" : "Off", reason));
        setConnected(online, state, qPrintable(reason));
    }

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
        // The worker has its own callback timeout. Also cover a blocked SDK
        // call, where the worker's timer cannot run. Reject late results.
        qt->connectionDeadline.setSingleShot(true);
        QObject::connect(&qt->connectionDeadline, &QTimer::timeout, c, [this] {
            if (!wanted || reconnecting || online) return;
            const auto phase = searching ? "discovery" : "connection";
            wanted = searching = false;
            awaitingCleanup = true;
            reportConnection(IPS_ALERT, QString("Sony %1 timed out. Waiting for SDK cleanup. Restart the driver if it remains busy.").arg(phase));
            camera->disconnectCamera();
        });
        QObject::connect(c, &SonyCamera::diagnosticMessage, c, [this](const QString &text) {
            // Keep the first property read, errors and stale callbacks. Routine
            // successful refreshes can otherwise obscure the connection trace.
            if (text.startsWith("Sony OnPropertyChanged: CrError_None") && !text.contains("stale")) return;
            if (!settings.isEmpty() && (text.startsWith("Sony GetDeviceProperties() returned CrError_None")
                || text.startsWith("Sony ReleaseDeviceProperties() returned CrError_None")
                || text.startsWith("BULB timer property value:") || text.startsWith("BULB timer property absent; SDK")
                || text.startsWith("Long-exposure noise reduction property value:"))) return;
            qt->trace(text);
        });
        QObject::connect(c, &SonyCamera::statusChanged, c, [this](const QString &text) { qt->trace(text); });
        QObject::connect(c, &SonyCamera::camerasDiscovered, c, [this](const QList<CameraInfo> &devices) {
            qt->trace(QString("Discovered %1 Sony USB camera(s).").arg(devices.size()));
            for (const auto &device : devices) qt->trace("Camera model: " + device.name);
            if (!wanted || !searching) return;
            searching = false;
            if (devices.size() != 1 || devices.first().simulated || devices.first().id.isEmpty() ||
                devices.first().name.simplified().compare("ILCE-7M4 (Sony USB)", Qt::CaseInsensitive) != 0) {
                wanted = false;
                qt->connectionDeadline.stop();
                reportConnection(IPS_ALERT, devices.isEmpty()
                    ? "No Sony USB camera found. Check PC Remote, USB permissions and other camera clients."
                    : devices.size() > 1 ? "Several Sony cameras found. Connect only the ILCE-7M4."
                    : "Expected one physical ILCE-7M4 with a USB identifier. Found " + devices.first().name);
                return;
            }
            reportConnection(IPS_BUSY, "Connecting to Sony camera: " + devices.first().name);
            camera->connectCamera(devices.first().id);
        });
        QObject::connect(c, &SonyCamera::reconnectionChanged, c, [this](bool active) {
            qt->trace(active ? "Sony reconnection started." : "Sony reconnection ended.");
            reconnecting = active;
        });
        QObject::connect(c, &SonyCamera::operationBusyChanged, c, [this](bool busy) {
            if (!busy) awaitingCleanup = false;
            if (!busy && disconnecting && !online) {
                disconnecting = false;
                reportConnection(IPS_IDLE, "Disconnected");
            }
        });
        QObject::connect(c, &SonyCamera::connectionChanged, c, [this](bool connected) {
            qt->connectionDeadline.stop();
            qt->trace(connected ? "Received connectionChanged(true)." : "Received connectionChanged(false).");
            if (connected && !wanted) { camera->disconnectCamera(); return; }
            if (!connected) {
                if (stage != Idle) finish(IPS_ALERT, "Camera disconnected. Exposure will not restart.");
                clearWrite();
                settings.clear();
                if (!reconnecting) { wanted = false; restore.clear(); }
            }
            online = connected;
            reportConnection(online ? IPS_OK : reconnecting ? IPS_BUSY : IPS_IDLE,
                             online ? "Sony ILCE-7M4 connected" : reconnecting ? "Waiting for the same camera" : "Disconnected");
            updateProperties();
            if (online) qt->trace("Registered exposure and image properties. Waiting for camera readback.");
        });
        QObject::connect(c, &SonyCamera::propertiesChanged, c, [this](const QList<CameraProperty> &properties) {
            if (!online) return;
            if (properties.isEmpty()) {
                qt->trace("Empty camera property list received.");
                return;
            }
            const bool first = settings.isEmpty();
            if (first) qt->trace(QString("Received %1 camera properties. Publishing CCD settings.").arg(properties.size()));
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
            if (first) qt->trace(QString("CCD settings published. ISO=%1 format=%2 shutter=%3")
                .arg(settings.value("iso").value, value, settings.value("shutter").value));
            if (confirmed && stage == WaitingForSettings) StartExposure(float(seconds.value));
            else if (confirmed && stage == Preparing) prepare();
        });
        QObject::connect(c, &SonyCamera::errorOccurred, c, [this](const QString &error) {
            message(error);
            if (!online && !reconnecting && wanted) {
                searching = wanted = false;
                qt->connectionDeadline.stop();
                reportConnection(IPS_ALERT, error);
            }
            if (!pending.isEmpty()) writeFailed(error);
        });
        qt->deadline.setSingleShot(true);
        QObject::connect(&qt->deadline, &QTimer::timeout, c, [this] { writeFailed("Camera setting readback timed out."); });
        QObject::connect(c, &SonyCamera::shutterRequested, c, [this](qint64 stamp) {
            if (stage != Capturing) return;
            frame.startUtcMs = stamp;
            started.start();
            qt->progress.start(250);
        });
        QObject::connect(&qt->progress, &QTimer::timeout, c, [this] {
            seconds.value = std::max(0., frame.seconds - started.elapsed() / 1000.);
            IDSetNumber(&exposure, nullptr);
            if (seconds.value == 0) qt->progress.stop();
        });
        QObject::connect(c, &SonyCamera::verifiedTransfer, c, [this](const QString &path) {
            if (stage == Capturing) {
                frame.path = path;
                qt->trace("Verified original handed to INDI: " + path);
            } else qt->trace("Late transfer retained without submission: " + path);
        });
        QObject::connect(c, &SonyCamera::captureOutcome, c, [this](bool success) {
            qt->trace(QString("Camera transfer outcome=%1, shutter timestamp=%2, file=%3")
                .arg(success).arg(frame.startUtcMs).arg(frame.path));
            if (stage == Cancelling) { finish(IPS_IDLE, "Cancelled. Camera result may be unknown."); return; }
            if (stage != Capturing) return;
            if (!success || frame.path.isEmpty() || !frame.startUtcMs) {
                finish(IPS_ALERT, "No confirmed exposure and transfer. Check camera status.");
                return;
            }
            qt->progress.stop();
            stage = Encoding;
            seconds.value = 0;
            IDSetNumber(&exposure, "%s", "Transfer verified. Preparing FITS.");
            qt->trace(QString("Starting asynchronous %1 decode of %2")
                .arg(frame.raw ? "LibRaw ARW" : "JPEG", frame.path));
            qt->decoding.setFuture(QtConcurrent::run(encode, frame));
        });
        QObject::connect(&qt->decoding, &QFutureWatcher<Image>::progressTextChanged, c,
                         [this](const QString &text) { if (!text.isEmpty()) qt->trace(text); });
        QObject::connect(&qt->decoding, &QFutureWatcher<Image>::finished, c, [this] {
            if (stage != Encoding) {
                qt->trace("Decode finished after cancellation or disconnect. Skipping BLOB, original retained.");
                return;
            }
            Image result;
            try {
                result = qt->decoding.future().takeResult();
            } catch (const std::exception &error) {
                result.error = "Image processing exception: " + QString::fromUtf8(error.what());
            } catch (...) {
                result.error = "Unexpected image processing exception.";
            }
            if (!result.error.isEmpty()) {
                finish(IPS_ALERT, result.error);
                return;
            }
            if (!result.fits.startsWith("SIMPLE  =") || result.fits.size() % 2880 != 0) {
                finish(IPS_ALERT, "Invalid FITS header or incomplete block. Skipping BLOB.");
                return;
            }
            qt->trace(QString("FITS generated in memory (%1 bytes). Submitting CCD1 .fits BLOB to indiserver.")
                      .arg(result.fits.size()));
            // As in INDI CCD::ExposureComplete, push the image first and
            // complete CCD_EXPOSURE only after the synchronous BLOB write.
            blob.blob = result.fits.data();
            blob.bloblen = blob.size = int(result.fits.size());
            images.s = IPS_OK;
            IDSetBLOB(&images, nullptr);
            blob.blob = nullptr;
            blob.bloblen = blob.size = 0;
            if (std::fflush(stdout) != 0 || std::ferror(stdout)) {
                finish(IPS_ALERT, "INDI output failed during CCD1 submission.");
                return;
            }
            // IDSetBLOB returns void. Even a server ping reply does not prove
            // any client subscribed, decoded the FITS or saved a photograph.
            qt->trace("IDSetBLOB returned. Ekos receipt and disk save are unconfirmed.");
            finish(IPS_OK, "CCD1 FITS submitted to INDI. Verify receipt in Ekos.");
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
        qt->deadline.stop();
        pending.clear();
    }

    void write(const QString &id, const QString &value)
    {
        pending = id;
        requested = value;
        qt->deadline.start(5500);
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
            qt->decoding.isRunning()) {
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
        const int selected = IUFindOnSwitchIndex(&frameType);
        if (selected < 0 || selected >= frameCount) {
            finish(IPS_ALERT, "Select a valid CCD frame type.");
            return false;
        }
        frame.type = frameOptions[selected].type;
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
                                     targetShutter == "BULB" ? int(frame.seconds) : 0, frame.type);
        }
    }

    bool AbortExposure()
    {
        if (stage == Capturing) {
            stage = Cancelling;
            qt->progress.stop();
            abortVector.s = IPS_BUSY;
            IDSetSwitch(&abortVector, nullptr);
            camera->cancelCapture();
        } else if (stage != Cancelling) finish(IPS_IDLE, "Cancelled.");
        return true;
    }

    void finish(IPState state, const QString &note)
    {
        qt->trace(QString("CCD_EXPOSURE %1. %2").arg(pstateStr(state), note));
        if (!frame.path.isEmpty()) {
            qt->trace("Automatic cleanup skipped. Recovery original: " + frame.path);
            frame.path.clear();
        }
        qt->progress.stop();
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
