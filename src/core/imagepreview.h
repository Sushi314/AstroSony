#pragma once

#include <QImage>
#include <QObject>
#include <QThread>

namespace AstroSony {

// Decodes a JPEG or the embedded JPEG preview of a TIFF-based Sony RAW file.
// The original file is opened read-only. A newer request supersedes older ones.
class ImagePreview final : public QObject {
    Q_OBJECT
public:
    explicit ImagePreview(QObject *parent = nullptr);
    ~ImagePreview() override;
    void load(const QString &path);
    void cancel();

signals:
    void ready(const QImage &image, const QString &path);
    void failed(const QString &path, const QString &reason);
    void requested(const QString &path, quint64 generation);

private:
    QThread thread_;
    quint64 generation_ = 0;
};

} // namespace AstroSony
