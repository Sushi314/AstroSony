#pragma once

#include "core/focusmeasurement.h"
#include <QWidget>

class QLabel;

namespace AstroSony {

// A compact presentation of the last measurement and bounded HFR history.
// The caller owns acquisition, star selection, measurement, and source labels.
class FocusWidget final : public QWidget {
public:
    explicit FocusWidget(QWidget *parent = nullptr);
    void setMeasurement(const FocusMeasurement &measurement, const QString &source);
    void clearMeasurements();

private:
    class Graph;
    QLabel *source_ = nullptr;
    QLabel *metrics_ = nullptr;
    QLabel *status_ = nullptr;
    Graph *graph_ = nullptr;
    QString sourceName_;
};
} // namespace AstroSony
