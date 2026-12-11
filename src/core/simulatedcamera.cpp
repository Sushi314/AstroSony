#include "simulatedcamera.h"

#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(cameraSimulator, "astrosony.camera.simulator")

namespace AstroSony {
namespace {
const QString simulatorId = QStringLiteral("simulator:astrosony");

QByteArray syntheticPreview()
{
    // PGM is a simple, portable preview format supported by Qt's image reader.
    // Its deterministic star field is synthetic and is never stored as RAW.
    constexpr int width = 320;
    constexpr int height = 240;
    QByteArray result("P5\n320 240\n255\n");
    const int start = result.size();
    result.resize(start + width * height);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const unsigned hash = (static_cast<unsigned>(x) * 73856093U)
                ^ (static_cast<unsigned>(y) * 19349663U);
            const int background = 3 + static_cast<int>(hash % 5);
            result[start + y * width + x] = static_cast<char>(background);
        }
    }
    constexpr int stars[][3] = {{30, 44, 182}, {71, 153, 235}, {129, 64, 200},
                                 {181, 111, 252}, {243, 37, 198}, {274, 185, 223},
                                 {94, 209, 148}, {215, 197, 170}, {300, 95, 154}};
    for (const auto &star : stars) {
        for (int dy = -2; dy <= 2; ++dy) {
            for (int dx = -2; dx <= 2; ++dx) {
                const int intensity = std::max(0, star[2] / (1 + dx * dx + dy * dy));
                const int index = start + (star[1] + dy) * width + star[0] + dx;
                result[index] = static_cast<char>(intensity);
            }
        }
    }
    return result;
}
} // namespace

SimulatedCamera::SimulatedCamera(QObject *parent)
    : CameraBackend(parent),
      properties_({{QStringLiteral("iso"), QStringLiteral("ISO"), QStringLiteral("800"),
                    {QStringLiteral("100"), QStringLiteral("200"), QStringLiteral("400"),
                     QStringLiteral("800"), QStringLiteral("1600"), QStringLiteral("3200")}, true},
                   {QStringLiteral("format"), QStringLiteral("Image format"), QStringLiteral("Synthetic preview"),
                    {QStringLiteral("Synthetic preview")}, false},
                   {QStringLiteral("battery"), QStringLiteral("Battery"), QStringLiteral("100% (simulated)"), {}, false}})
{
    exposureTimer_.setParent(this);
    exposureTimer_.setSingleShot(true);
    connect(&exposureTimer_, &QTimer::timeout, this, [this] {
        qCInfo(cameraSimulator) << "Simulated exposure completed";
        emit captureFinished(syntheticPreview());
    });
}

void SimulatedCamera::discover()
{
    emit camerasDiscovered({{simulatorId, QStringLiteral("AstroSony simulated camera"), true}});
}

void SimulatedCamera::connectCamera(const QString &id)
{
    if (id != simulatorId) {
        emit errorOccurred(QStringLiteral("Simulated camera was not found."));
        return;
    }
    if (connected_)
        return;
    connected_ = true;
    qCInfo(cameraSimulator) << "Connected simulated camera";
    emit connectionChanged(true);
    if (connected_)
        emit propertiesChanged(properties_);
}

void SimulatedCamera::disconnectCamera()
{
    if (!connected_)
        return;
    connected_ = false;
    cancelCapture();
    qCInfo(cameraSimulator) << "Disconnected simulated camera";
    emit connectionChanged(false);
    emit propertiesChanged({});
}

void SimulatedCamera::setProperty(const QString &id, const QString &value)
{
    if (!connected_) {
        emit errorOccurred(QStringLiteral("Connect the simulated camera first."));
        return;
    }
    if (exposureTimer_.isActive()) {
        emit errorOccurred(QStringLiteral("Camera settings cannot be changed during an exposure."));
        return;
    }
    for (auto &property : properties_) {
        if (property.id == id) {
            if (!property.writable || !property.choices.contains(value)) {
                emit errorOccurred(QStringLiteral("Unsupported simulated camera property value."));
                return;
            }
            property.value = value;
            qCInfo(cameraSimulator) << "Simulated property changed:" << id << value;
            emit propertiesChanged(properties_);
            return;
        }
    }
    emit errorOccurred(QStringLiteral("Unknown simulated camera property."));
}

void SimulatedCamera::capture(int exposureMs)
{
    if (!connected_) {
        emit errorOccurred(QStringLiteral("Connect the simulated camera first."));
        return;
    }
    if (exposureTimer_.isActive()) {
        emit errorOccurred(QStringLiteral("A simulated exposure is already in progress."));
        return;
    }
    // One millisecond to 24 hours; an int is sufficient for both bounds.
    if (exposureMs < 1 || exposureMs > 24 * 60 * 60 * 1000) {
        emit errorOccurred(QStringLiteral("Exposure must be between 1 ms and 24 hours."));
        return;
    }
    exposureTimer_.start(exposureMs);
    qCInfo(cameraSimulator) << "Simulated exposure started, milliseconds:" << exposureMs;
    emit captureStarted(exposureMs);
}

void SimulatedCamera::cancelCapture()
{
    if (!exposureTimer_.isActive())
        return;
    exposureTimer_.stop();
    qCInfo(cameraSimulator) << "Simulated exposure cancelled";
    emit captureCancelled();
}

} // namespace AstroSony
