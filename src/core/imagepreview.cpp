#include "imagepreview.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <QtEndian>
#include <algorithm>
#include <limits>

namespace AstroSony {
namespace {

constexpr quint32 maxJpegBytes = 64 * 1024 * 1024;
constexpr int maxDirectories = 128;
constexpr int maxEntries = 4096;

class TiffPreview {
public:
    explicit TiffPreview(QFile &file) : file_(file) {}

    QByteArray jpeg()
    {
        const auto header = at(0, 8);
        if (header.size() != 8) return {};
        little_ = header.left(2) == "II";
        if (!little_ && header.left(2) != "MM") return {};
        if (u16(header.constData() + 2) != 42) return {};
        QList<quint32> pending{u32(header.constData() + 4)};
        QSet<quint32> visited;
        QList<QPair<quint32, quint32>> candidates;
        while (!pending.isEmpty() && visited.size() < maxDirectories) {
            const quint32 offset = pending.takeLast();
            if (!offset || visited.contains(offset)) continue;
            visited.insert(offset);
            const auto countData = at(offset, 2);
            if (countData.size() != 2) continue;
            const auto count = u16(countData.constData());
            if (count > maxEntries) continue;
            const auto entries = at(quint64(offset) + 2, quint64(count) * 12 + 4);
            if (entries.size() != count * 12 + 4) continue;
            quint32 jpegOffset = 0, jpegSize = 0, stripOffset = 0, stripSize = 0, compression = 0;
            for (int i = 0; i < count; ++i) {
                const char *entry = entries.constData() + i * 12;
                const quint16 tag = u16(entry), type = u16(entry + 2);
                const quint32 n = u32(entry + 4);
                if ((type != 3 && type != 4) || !n) continue;
                const int width = type == 3 ? 2 : 4;
                const quint64 bytes = quint64(n) * width;
                if (bytes > 4096) continue;
                const QByteArray value = bytes <= 4 ? QByteArray(entry + 8, 4) : at(u32(entry + 8), bytes);
                if (value.size() < bytes) continue;
                auto number = [&](quint32 index) -> quint32 {
                    const char *p = value.constData() + index * width;
                    return width == 2 ? u16(p) : u32(p);
                };
                if (tag == 330 || tag == 34665) {
                    for (quint32 j = 0; j < n; ++j) pending.append(number(j));
                } else if (n == 1) {
                    if (tag == 513) jpegOffset = number(0);
                    else if (tag == 514) jpegSize = number(0);
                    else if (tag == 259) compression = number(0);
                    else if (tag == 273) stripOffset = number(0);
                    else if (tag == 279) stripSize = number(0);
                }
            }
            if (jpegOffset && jpegSize && jpegSize <= maxJpegBytes) candidates.append({jpegOffset, jpegSize});
            if ((compression == 6 || compression == 7) && stripOffset && stripSize && stripSize <= maxJpegBytes)
                candidates.append({stripOffset, stripSize});
            pending.append(u32(entries.constData() + count * 12));
        }
        std::sort(candidates.begin(), candidates.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
        for (const auto &candidate : candidates) {
            auto bytes = at(candidate.first, candidate.second);
            if (bytes.startsWith("\xff\xd8")) return bytes;
        }
        return {};
    }

private:
    QByteArray at(quint64 offset, quint64 count)
    {
        const auto size = file_.size();
        if (size < 0 || offset > quint64(size) || count > quint64(size) - offset ||
            count > quint64(std::numeric_limits<int>::max()) || !file_.seek(qint64(offset))) return {};
        return file_.read(qint64(count));
    }
    quint16 u16(const char *p) const { return little_ ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p); }
    quint32 u32(const char *p) const { return little_ ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p); }
    QFile &file_;
    bool little_ = false;
};

QImage decode(const QString &path, QString &reason)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { reason = file.errorString(); return {}; }
    QByteArray jpeg;
    const auto header = file.peek(4);
    if (header.startsWith("II") || header.startsWith("MM")) {
        jpeg = TiffPreview(file).jpeg();
        if (jpeg.isEmpty()) { reason = QObject::tr("No supported embedded JPEG preview was found in the RAW file."); return {}; }
    } else {
        if (!file.seek(0)) { reason = file.errorString(); return {}; }
    }
    QBuffer buffer(&jpeg);
    if (!jpeg.isEmpty()) buffer.open(QIODevice::ReadOnly);
    QImageReader reader(jpeg.isEmpty() ? static_cast<QIODevice *>(&file) : static_cast<QIODevice *>(&buffer));
    reader.setAutoTransform(true);
    // Prevent huge allocations when opening malformed or full-resolution files.
    const auto size = reader.size();
    if (size.isValid() && (size.width() > 4096 || size.height() > 4096))
        reader.setScaledSize(size.scaled(4096, 4096, Qt::KeepAspectRatio));
    auto image = reader.read();
    if (image.isNull()) reason = reader.errorString();
    return image;
}

} // namespace

ImagePreview::ImagePreview(QObject *parent) : QObject(parent)
{
    auto *worker = new QObject;
    worker->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker, &QObject::deleteLater);
    connect(this, &ImagePreview::requested, worker, [this](const QString &path, quint64 generation) {
        QString reason;
        const QImage image = decode(path, reason);
        // The context removes the queued completion if this loader is destroyed.
        QMetaObject::invokeMethod(this, [this, path, generation, image, reason] {
            if (generation != generation_) return;
            if (image.isNull()) emit failed(path, reason);
            else emit ready(image, path);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
    thread_.start();
}

ImagePreview::~ImagePreview()
{
    thread_.quit();
    thread_.wait();
}

void ImagePreview::load(const QString &path) { emit requested(path, ++generation_); }
void ImagePreview::cancel() { ++generation_; }

} // namespace AstroSony
