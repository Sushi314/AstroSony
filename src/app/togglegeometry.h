#pragma once

#include <QRectF>
#include <QSizeF>

namespace AstroSony {

struct ToggleGeometry {
    QRectF track;
    QRectF thumb;
};

// Keep the 12-pixel thumb, with a two-pixel inset in a 16-pixel track.
inline ToggleGeometry toggleGeometry(const QSizeF &size, bool checked)
{
    constexpr qreal thumbSize = 12.0;
    constexpr qreal padding = 2.0;
    constexpr qreal trackHeight = thumbSize + 2.0 * padding;
    const QRectF track(1.0, (size.height() - trackHeight) / 2.0,
                       size.width() - 2.0, trackHeight);
    const qreal x = checked ? track.right() - padding - thumbSize : track.left() + padding;
    const QRectF thumb(x, track.center().y() - thumbSize / 2.0, thumbSize, thumbSize);
    return {track, thumb};
}

} // namespace AstroSony
