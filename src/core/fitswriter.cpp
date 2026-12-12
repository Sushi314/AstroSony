#include "fitswriter.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <cmath>

#ifdef ASTROSONY_HAS_CFITSIO
#include <fitsio.h>
#include <algorithm>
#include <vector>
#endif

namespace AstroSony {
namespace {
#ifdef ASTROSONY_HAS_CFITSIO
QString errorText(int status)
{
    char text[FLEN_STATUS]{};
    fits_get_errstatus(status, text);
    return QString::fromLatin1(text);
}

QString writeAndVerify(const RawFramePtr &frame, const QString &destination, const FitsMetadata &metadata)
{
    if (!frame || frame->width <= 0 || frame->height <= 0 ||
        qint64(frame->width) * frame->height != frame->pixels.size())
        return QObject::tr("The RAW sensor plane is invalid.");
    if (QFileInfo::exists(destination)) return QObject::tr("The FITS destination already exists.");
    const auto folder = QFileInfo(destination).absolutePath();
    QTemporaryFile staged(QDir(folder).filePath(".astrosony-fits-XXXXXX.tmp"));
    staged.setAutoRemove(true);
    if (!staged.open()) return QObject::tr("Cannot create a temporary FITS file in the destination folder.");
    const QString tempName = staged.fileName();
    staged.close();
    // CFITSIO's native file driver creates its own file. Use an unpredictable
    // reserved name in the destination directory and never clobber a target.
    if (!staged.remove()) return QObject::tr("Cannot prepare the temporary FITS file.");
    const QByteArray nativeName = QFile::encodeName(tempName);
#ifdef Q_OS_WIN
    if (QFile::decodeName(nativeName) != tempName)
        return QObject::tr("CFITSIO cannot open this folder name; choose a folder supported by the Windows system encoding.");
#endif
    fitsfile *file = nullptr;
    int status = 0;
    fits_create_diskfile(&file, nativeName.constData(), &status);
    if (status) return QObject::tr("Cannot create FITS file: %1").arg(errorText(status));
    long axes[2] = {frame->width, frame->height};
    fits_create_img(file, USHORT_IMG, 2, axes, &status);
    fits_write_img(file, TUSHORT, 1, frame->pixels.size(), const_cast<quint16 *>(frame->pixels.constData()), &status);

    if (frame->cfa.size() == 4) {
        QByteArray pattern;
        for (int i = 0; i < 4; ++i) {
            const auto channel = static_cast<unsigned char>(frame->cfa[i]);
            if (channel >= frame->colourDescription.size()) { pattern.clear(); break; }
            const char colour = frame->colourDescription[channel];
            if (colour != 'R' && colour != 'G' && colour != 'B') { pattern.clear(); break; }
            pattern.append(colour);
        }
        if (pattern.size() == 4)
            fits_update_key(file, TSTRING, "BAYERPAT", pattern.data(), "Sensor colour pattern at first pixel", &status);
    }
    if (metadata.exposureSeconds && std::isfinite(*metadata.exposureSeconds) && *metadata.exposureSeconds > 0) {
        double exposure = *metadata.exposureSeconds;
        fits_update_key(file, TDOUBLE, "EXPTIME", &exposure, "Exposure time in seconds", &status);
    }
    if (metadata.iso && *metadata.iso > 0) {
        int iso = *metadata.iso;
        fits_update_key(file, TINT, "ISOSPEED", &iso, "ISO sensitivity", &status);
    }
    if (metadata.observationUtc.isValid()) {
        QByteArray timestamp = metadata.observationUtc.toUTC().toString(Qt::ISODateWithMs).toLatin1();
        fits_update_key(file, TSTRING, "DATE-OBS", timestamp.data(), "Observation timestamp UTC", &status);
    }
    if (!metadata.camera.isEmpty()) {
        QByteArray camera = metadata.camera.toLatin1();
        if (QString::fromLatin1(camera) == metadata.camera)
            fits_update_key(file, TSTRING, "INSTRUME", camera.data(), "Camera model", &status);
    }
    int closeStatus = 0;
    fits_close_file(file, &closeStatus);
    file = nullptr;
    if (!status) status = closeStatus;
    if (status) { QFile::remove(tempName); return QObject::tr("FITS write failed: %1").arg(errorText(status)); }

    fits_open_diskfile(&file, nativeName.constData(), READONLY, &status);
    int naxis = 0;
    long writtenAxes[2]{};
    fits_get_img_dim(file, &naxis, &status);
    fits_get_img_size(file, 2, writtenAxes, &status);
    bool matches = !status && naxis == 2 && writtenAxes[0] == axes[0] && writtenAxes[1] == axes[1];
    std::vector<quint16> check(65536);
    const qint64 count = frame->pixels.size();
    for (qint64 offset = 0; matches && offset < count; offset += qint64(check.size())) {
        const qint64 length = std::min<qint64>(qint64(check.size()), count - offset);
        int anyNull = 0;
        fits_read_img(file, TUSHORT, offset + 1, length, nullptr, check.data(), &anyNull, &status);
        matches = !status && !anyNull && std::equal(check.begin(), check.begin() + length, frame->pixels.constData() + offset);
    }
    closeStatus = 0;
    if (file) fits_close_file(file, &closeStatus);
    if (!status) status = closeStatus;
    if (!matches || status) {
        QFile::remove(tempName);
        return status ? QObject::tr("FITS verification failed: %1").arg(errorText(status)) : QObject::tr("FITS verification failed: sensor pixels or dimensions differ.");
    }
    if (!QFile::rename(tempName, destination)) {
        QFile::remove(tempName);
        return QObject::tr("Cannot save FITS file; the destination may already exist.");
    }
    return {};
}
#endif
} // namespace

FitsWriter::FitsWriter(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<RawFramePtr>();
    qRegisterMetaType<FitsMetadata>();
    auto *worker = new QObject;
    worker->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &FitsWriter::requested, worker, [this](const RawFramePtr &frame, const QString &destination, const FitsMetadata &metadata) {
#ifdef ASTROSONY_HAS_CFITSIO
        const QString error = writeAndVerify(frame, destination, metadata);
#else
        Q_UNUSED(frame);
        Q_UNUSED(metadata);
        const QString error = tr("FITS conversion is unavailable: CFITSIO was not found at build time.");
#endif
        QMetaObject::invokeMethod(this, [this, destination, error] {
            busy_ = false;
            if (error.isEmpty()) emit completed(destination);
            else emit failed(destination, error);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    thread_.start();
}
FitsWriter::~FitsWriter() { thread_.quit(); thread_.wait(); }
bool FitsWriter::available()
{
#ifdef ASTROSONY_HAS_CFITSIO
    return true;
#else
    return false;
#endif
}
void FitsWriter::write(RawFramePtr frame, const QString &destination, const FitsMetadata &metadata)
{
    // Do not queue arbitrarily many full-resolution RAW frames in memory.
    if (busy_) {
        emit failed(destination, tr("Another FITS conversion is still in progress."));
        return;
    }
    busy_ = true;
    emit requested(frame, destination, metadata);
}
} // namespace AstroSony
