#pragma once

#include "focusmeasurement.h"
#include "rawimageloader.h"
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QThread>

namespace AstroSony {

// Each request copies only a small image region on a dedicated worker.
class FocusProcessor final : public QObject {
    Q_OBJECT
public:
    explicit FocusProcessor(QObject *parent = nullptr);
    ~FocusProcessor() override;
    void measure(const QImage &image, RawFramePtr raw, QPoint position, const QString &source);
    void cancel();
signals:
    void ready(const AstroSony::FocusMeasurement &result, const QString &source);
    void requested(const QImage &image, AstroSony::RawFramePtr raw, QPoint position, QString source, quint64 generation);
private:
    QThread thread_;
    quint64 generation_ = 0;
};
}
