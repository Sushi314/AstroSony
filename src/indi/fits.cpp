#include "fits.h"

#include <QDateTime>
#include <QFile>
#include <QImageReader>
#include <QTimeZone>
#include <fitsio.h>
#include <libraw/libraw.h>
#include <cmath>
#include <memory>

namespace AstroSony::Indi {

static Image buildFits(QPromise<Image> &job, const Exposure &exposure)
{
    const bool raw = exposure.raw;
    const int w = raw ? rawWidth : jpegWidth;
    const int h = raw ? rawHeight : jpegHeight;
    const auto path = QFile::encodeName(exposure.path);
    double seconds = exposure.seconds;
    int iso = exposure.iso;
    bool exifTime = false;
    std::unique_ptr<LibRaw> decoder;
    QImage jpeg;
    if (raw) {
        decoder = std::make_unique<LibRaw>();
        int rc = decoder->open_file(path.constData());
        if (rc != LIBRAW_SUCCESS)
            return {{}, QStringLiteral("LibRaw open failed (%1). %2").arg(rc).arg(QString::fromLatin1(libraw_strerror(rc)))};
        rc = decoder->unpack();
        if (rc != LIBRAW_SUCCESS)
            return {{}, QStringLiteral("LibRaw unpack failed (%1). %2").arg(rc).arg(QString::fromLatin1(libraw_strerror(rc)))};
        const auto &data = decoder->imgdata;
        const auto &s = data.sizes;
        if (QByteArray(data.idata.model) != "ILCE-7M4" || !data.rawdata.raw_image ||
            s.width != w || s.height != h || s.left_margin + w > s.raw_width ||
            s.top_margin + h > s.raw_height || s.raw_pitch < s.raw_width * sizeof(ushort) ||
            s.raw_pitch % sizeof(ushort) || !data.idata.filters || data.idata.filters == 9)
            return {{}, QString("Unexpected RAW geometry for %1, stored %2x%3, active %4x%5. Use full-size ILCE-7M4 RAW.")
                .arg(QString::fromLatin1(data.idata.model)).arg(s.raw_width).arg(s.raw_height).arg(s.width).arg(s.height)};
        QByteArray pattern;
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x)
                pattern.append(data.idata.cdesc[decoder->COLOR(y, x)]);
        if (pattern != "RGGB") return {{}, "Unrecognized active-area Bayer pattern."};
        if (data.other.shutter > 0 && std::isfinite(data.other.shutter)) {
            seconds = data.other.shutter;
            exifTime = true;
        }
        if (data.other.iso_speed > 0 && std::isfinite(data.other.iso_speed)) iso = qRound(data.other.iso_speed);
    } else {
        QImageReader reader(exposure.path, "jpeg");
        if (reader.size() != QSize(w, h)) return {{}, "Use full-frame, 3:2, L JPEG on the ILCE-7M4."};
        jpeg = reader.read().convertToFormat(QImage::Format_RGB888);
        if (jpeg.isNull()) return {{}, "JPEG decode failed. " + reader.errorString()};
    }

    job.setProgressValueAndText(1, QString("%1 decoded, %2x%3. Starting CFITSIO encoding (%4 s, ISO %5).")
        .arg(raw ? "LibRaw RGGB" : "JPEG RGB").arg(w).arg(h).arg(seconds).arg(iso));
    // One FITS header block and a block-aligned payload. CFITSIO applies the
    // standard unsigned offset. Never demosaic, stretch or subtract black.
    constexpr qsizetype block = 2880;
    const qsizetype payload = qsizetype(w) * h * (raw ? 2 : 3);
    QByteArray bytes(block + ((payload + block - 1) / block) * block, '\0');
    void *buffer = bytes.data();
    size_t size = size_t(bytes.size());
    fitsfile *file = nullptr;
    int status = 0;
    fits_create_memfile(&file, &buffer, &size, 0, nullptr, &status);
    long axes[] = {w, h, 3};
    fits_create_img(file, raw ? USHORT_IMG : BYTE_IMG, raw ? 2 : 3, axes, &status);
    const auto stringKey = [&](const char *key, const QByteArray &value, const char *note = nullptr) {
        fits_update_key_str(file, key, value.constData(), note, &status);
    };
    stringKey("INSTRUME", "Sony ILCE-7M4");
    stringKey("IMAGETYP", frameTypeSuffix(exposure.type).toLatin1());
    stringKey("DATE-OBS", QDateTime::fromMSecsSinceEpoch(exposure.startUtcMs, QTimeZone::UTC)
                               .toString("yyyy-MM-dd'T'HH:mm:ss.zzz").toLatin1(), "UTC host shutter command");
    fits_update_key_dbl(file, "EXPTIME", seconds, 9, exifTime ? "Seconds from ARW" : "Requested seconds", &status);
    if (iso > 0) fits_update_key_lng(file, "ISOSPEED", iso, nullptr, &status);
    for (auto key : {"XPIXSZ", "YPIXSZ"}) fits_update_key_dbl(file, key, pitch, 3, "Approx. micrometers", &status);
    for (auto key : {"XBINNING", "YBINNING"}) fits_update_key_lng(file, key, 1, nullptr, &status);
    stringKey("ROWORDER", "TOP-DOWN");
    if (raw) {
        stringKey("BAYERPAT", "RGGB");
        for (auto key : {"XBAYROFF", "YBAYROFF"}) fits_update_key_lng(file, key, 0, nullptr, &status);
        const auto &data = decoder->imgdata;
        const auto &s = data.sizes;
        for (int y = 0; y < h && !status; ++y) {
            auto *line = data.rawdata.raw_image + (s.top_margin + y) * (s.raw_pitch / sizeof(ushort)) + s.left_margin;
            fits_write_img(file, TUSHORT, 1L + y * w, w, line, &status);
        }
    } else {
        stringKey("ORIGIN", "Camera JPEG (rendered RGB)");
        QByteArray plane(w * h, Qt::Uninitialized);
        for (int c = 0; c < 3 && !status; ++c) {
            for (int y = 0; y < h; ++y) {
                const auto *line = jpeg.constScanLine(y);
                char *dst = plane.data() + y * w;
                for (int x = 0; x < w; ++x) dst[x] = char(line[3 * x + c]);
            }
            fits_write_img(file, TBYTE, 1L + c * w * h, w * h, plane.data(), &status);
        }
    }
    if (file) fits_close_file(file, &status);
    if (status) {
        char reason[FLEN_STATUS];
        fits_get_errstatus(status, reason);
        return {{}, QStringLiteral("FITS encoding failed (%1). %2").arg(status).arg(QString::fromLatin1(reason))};
    }
    return {std::move(bytes), {}};
}

void encode(QPromise<Image> &job, const Exposure &exposure)
{
    job.setProgressRange(0, 2);
    job.addResult(buildFits(job, exposure));
}

} // namespace AstroSony::Indi
