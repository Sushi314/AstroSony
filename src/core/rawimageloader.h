#pragma once

#include <QByteArray>
#include <QObject>
#include <QSharedPointer>
#include <QThread>
#include <QVector>
#include <atomic>

namespace AstroSony {

// Visible-area sensor samples exactly as unpacked by LibRaw. No black-level
// subtraction, white balance, demosaicing, gamma or colour conversion is done.
// CFA entries are LibRaw colour indices (see colourDescription). Empty CFA
// means that the sensor is not a supported 2x2 Bayer mosaic.
struct RawFrame {
    int width = 0;
    int height = 0;
    QVector<quint16> pixels;
    quint32 blackLevel = 0;
    quint32 whiteLevel = 0;
    quint32 channelBlack[4]{};
    QByteArray cfa;
    QByteArray colourDescription;
    // LibRaw-parsed image metadata, not independent camera measurements.
    // Zero or empty means unavailable. Camera clock/timezone is not assumed.
    double exposureSeconds = 0;
    double isoSpeed = 0;
    QString cameraModel;
};
using RawFramePtr = QSharedPointer<const RawFrame>;

// Own worker and cancellation generation: RAW unpacking never occupies either
// the GUI or the camera SDK worker. New requests supersede earlier requests.
class RawImageLoader final : public QObject {
    Q_OBJECT
public:
    explicit RawImageLoader(QObject *parent = nullptr);
    ~RawImageLoader() override;
    static bool available();
    void load(const QString &path);
    void cancel();

signals:
    void ready(AstroSony::RawFramePtr frame, const QString &path);
    void failed(const QString &path, const QString &reason);
    void requested(const QString &path, quint64 generation);

private:
    QThread thread_;
    std::atomic<quint64> generation_{0};
};

} // namespace AstroSony

Q_DECLARE_METATYPE(AstroSony::RawFramePtr)
