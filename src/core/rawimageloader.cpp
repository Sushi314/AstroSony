#include "rawimageloader.h"

#include <QCoreApplication>
#include <QFile>
#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

#ifdef ASTROSONY_HAS_LIBRAW
#include <libraw/libraw.h>
#endif

namespace AstroSony {
namespace {

#ifdef ASTROSONY_HAS_LIBRAW
struct ProgressContext { std::atomic<quint64> *generation; quint64 expected; };
int progress(void *context, LibRaw_progress, int, int)
{
    auto *p = static_cast<ProgressContext *>(context);
    return p->generation->load() != p->expected;
}

RawFramePtr decode(const QString &path, QString &reason, std::atomic<quint64> &generation, quint64 expected)
{
    using RawHandle = std::unique_ptr<libraw_data_t, decltype(&libraw_close)>;
    RawHandle raw(libraw_init(0), &libraw_close);
    if (!raw) { reason = QObject::tr("Could not initialize LibRaw."); return {}; }
    ProgressContext progressContext{&generation, expected};
    libraw_set_progress_handler(raw.get(), &progress, &progressContext);
#ifdef Q_OS_WIN
    int result = libraw_open_wfile(raw.get(), reinterpret_cast<const wchar_t *>(path.utf16()));
#else
    const QByteArray nativePath = QFile::encodeName(path);
    int result = libraw_open_file(raw.get(), nativePath.constData());
#endif
    if (result == LIBRAW_SUCCESS) result = libraw_unpack(raw.get());
    if (result != LIBRAW_SUCCESS) { reason = QString::fromUtf8(libraw_strerror(result)); return {}; }

    const auto &sizes = raw->sizes;
    const quint64 count = quint64(sizes.width) * sizes.height;
    // Restrict unsupported layouts and malformed dimensions before allocating.
    // Two bytes per sample; 512 MiB maximum protects against malformed files.
    if (!raw->rawdata.raw_image || !sizes.width || !sizes.height ||
        count > 268435456 || sizes.left_margin + sizes.width > sizes.raw_width ||
        sizes.top_margin + sizes.height > sizes.raw_height ||
        sizes.raw_pitch < unsigned(sizes.raw_width) * sizeof(quint16)) {
        reason = QObject::tr("This RAW sensor layout or image size is not supported.");
        return {};
    }
    auto frame = QSharedPointer<RawFrame>::create();
    frame->width = sizes.width;
    frame->height = sizes.height;
    frame->blackLevel = raw->color.black;
    frame->whiteLevel = raw->color.maximum;
    if (std::isfinite(raw->other.shutter) && raw->other.shutter > 0)
        frame->exposureSeconds = raw->other.shutter;
    if (std::isfinite(raw->other.iso_speed) && raw->other.iso_speed > 0 && raw->other.iso_speed != 65535)
        frame->isoSpeed = raw->other.iso_speed;
    const QByteArray model(raw->idata.model, int(sizeof(raw->idata.model)));
    frame->cameraModel = QString::fromUtf8(model.constData(), int(model.indexOf('\0') < 0 ? model.size() : model.indexOf('\0'))).trimmed();
    for (int i = 0; i != 4; ++i) frame->channelBlack[i] = raw->color.cblack[i];
    frame->colourDescription = QByteArray(raw->idata.cdesc, 4);
    if (raw->idata.filters >= 1000) {
        // LibRaw's filter encoding can represent more than a 2x2 pattern.
        // Report a Bayer pattern only when the full encoded cycle repeats.
        bool bayer = true;
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 2; ++x)
                if (libraw_COLOR(raw.get(), y, x) != libraw_COLOR(raw.get(), y % 2, x)) bayer = false;
        if (bayer) {
            for (int y = 0; y != 2; ++y)
                for (int x = 0; x != 2; ++x)
                    frame->cfa.append(char(libraw_COLOR(raw.get(), y, x)));
        }
    }
    frame->pixels.resize(qsizetype(count));
    const auto *bytes = reinterpret_cast<const char *>(raw->rawdata.raw_image);
    for (int y = 0; y < frame->height; ++y) {
        if (generation.load() != expected) return {};
        const auto *row = reinterpret_cast<const quint16 *>(bytes + (quint64(y) + sizes.top_margin) * sizes.raw_pitch);
        std::copy_n(row + sizes.left_margin, frame->width, frame->pixels.data() + qsizetype(y) * frame->width);
    }
    return frame;
}
#endif
} // namespace

RawImageLoader::RawImageLoader(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<RawFramePtr>();
    auto *worker = new QObject;
    worker->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &RawImageLoader::requested, worker, [this](const QString &path, quint64 expected) {
        if (generation_.load() != expected) return;
        QString reason;
#ifdef ASTROSONY_HAS_LIBRAW
        auto frame = decode(path, reason, generation_, expected);
#else
        RawFramePtr frame;
        reason = tr("Full-resolution RAW decoding is unavailable: LibRaw was not found at build time.");
#endif
        QMetaObject::invokeMethod(this, [this, path, expected, frame, reason] {
            if (generation_.load() != expected) return;
            if (frame) emit ready(frame, path);
            else emit failed(path, reason);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    thread_.start();
}

RawImageLoader::~RawImageLoader()
{
    cancel();
    thread_.quit();
    thread_.wait();
}

bool RawImageLoader::available()
{
#ifdef ASTROSONY_HAS_LIBRAW
    return true;
#else
    return false;
#endif
}

void RawImageLoader::load(const QString &path) { emit requested(path, ++generation_); }
void RawImageLoader::cancel() { ++generation_; }

} // namespace AstroSony
