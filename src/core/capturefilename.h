#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace AstroSony {

// Stable identifiers, independent of translated labels in the user interface.
enum class CaptureFrameType { Light, Dark, Flat, Bias, DarkFlat };

inline QString frameTypeSuffix(CaptureFrameType type)
{
    switch (type) {
    case CaptureFrameType::Light: return QStringLiteral("Light");
    case CaptureFrameType::Dark: return QStringLiteral("Dark");
    case CaptureFrameType::Flat: return QStringLiteral("Flat");
    case CaptureFrameType::Bias: return QStringLiteral("Bias");
    case CaptureFrameType::DarkFlat: return QStringLiteral("DarkFlat");
    }
    return {};
}

// All files in a capture share a collision index, including RAW/JPEG pairs.
// Actual copies must still use an exclusive/no-overwrite operation: this check
// cannot reserve a path against a concurrent writer.
inline QStringList captureTargetPaths(const QStringList &sources, const QString &destination,
                                      CaptureFrameType type)
{
    const QString frame = frameTypeSuffix(type);
    if (sources.isEmpty() || destination.isEmpty() || frame.isEmpty()) return {};
    for (int index = 0; index < 100000; ++index) {
        QStringList targets;
        bool conflict = false;
        for (const QString &source : sources) {
            const QFileInfo info(source);
            if (info.completeBaseName().isEmpty() || info.suffix().isEmpty()) return {};
            const QString name = info.completeBaseName() + QLatin1Char('_') + frame
                + (index ? QStringLiteral("_%1").arg(index) : QString())
                + QLatin1Char('.') + info.suffix();
            const QString target = QDir(destination).filePath(name);
            // Two files resolving to the same destination remain ambiguous for
            // every index; do not spin through the collision limit.
            if (targets.contains(target, Qt::CaseInsensitive)) return {};
            if (QFileInfo::exists(target)) {
                conflict = true;
                break;
            }
            targets.append(target);
        }
        if (!conflict) return targets;
    }
    return {};
}

} // namespace AstroSony
