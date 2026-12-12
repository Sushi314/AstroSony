#pragma once

#include "rawimageloader.h"
#include <QDateTime>
#include <QObject>
#include <QThread>
#include <optional>

namespace AstroSony {

// Supply only metadata verified for this specific exposure, not current camera
// state read after capture. Unavailable metadata must remain unset.
struct FitsMetadata {
    std::optional<double> exposureSeconds;
    std::optional<int> iso;
    QDateTime observationUtc;
    QString camera;
};

// Work is serialized on a dedicated thread, separate from camera operations.
// A successful signal means the written pixels were read back and compared.
class FitsWriter final : public QObject {
    Q_OBJECT
public:
    explicit FitsWriter(QObject *parent = nullptr);
    ~FitsWriter() override;
    static bool available();
    void write(RawFramePtr frame, const QString &destination, const FitsMetadata &metadata = {});
signals:
    void completed(const QString &destination);
    void failed(const QString &destination, const QString &reason);
    void requested(AstroSony::RawFramePtr frame, const QString &destination, AstroSony::FitsMetadata metadata);
private:
    QThread thread_;
    bool busy_ = false;
};
} // namespace AstroSony

Q_DECLARE_METATYPE(AstroSony::FitsMetadata)
