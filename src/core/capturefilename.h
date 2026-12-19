#pragma once

#include <QDir>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <limits>

namespace AstroSony {

// Stable identifiers, independent of translated labels in the user interface.
enum class CaptureFrameType { Light, Dark, Flat, Bias, DarkFlat, TestImage };

inline QString frameTypeSuffix(CaptureFrameType type)
{
    switch (type) {
    case CaptureFrameType::Light: return QStringLiteral("Light");
    case CaptureFrameType::Dark: return QStringLiteral("Dark");
    case CaptureFrameType::Flat: return QStringLiteral("Flat");
    case CaptureFrameType::Bias: return QStringLiteral("Bias");
    case CaptureFrameType::DarkFlat: return QStringLiteral("DarkFlat");
    case CaptureFrameType::TestImage: return QStringLiteral("TestImage");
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
    // An ARW and a JPEG with the same numbered stem are naturally interpreted
    // as a pair. Reserve a collision index across both formats and all frame
    // types, even when this capture transfers only one of those formats.
    QSet<int> occupied;
    const QStringList entries = QDir(destination).entryList(
        QDir::Files | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
    QSet<QString> checkedStems;
    for (const QString &source : sources) {
        const QString stem = QFileInfo(source).completeBaseName();
        if (checkedStems.contains(stem.toCaseFolded())) continue;
        checkedStems.insert(stem.toCaseFolded());
        const QString prefix = QRegularExpression::escape(stem);
        const QRegularExpression grouped(
            QStringLiteral("^%1_(?:Light|Dark|Flat|Bias|DarkFlat|TestImage)(?:_(\\d+))?\\.(?:ARW|JPE?G)$").arg(prefix),
            QRegularExpression::CaseInsensitiveOption);
        const QRegularExpression native(
            QStringLiteral("^%1\\.(?:ARW|JPE?G)$").arg(prefix),
            QRegularExpression::CaseInsensitiveOption);
        for (const QString &entry : entries) {
            const auto match = grouped.match(entry);
            if (match.hasMatch()) {
                bool valid = false;
                const int index = match.captured(1).isEmpty() ? 0 : match.captured(1).toInt(&valid);
                if (match.captured(1).isEmpty() || valid) occupied.insert(index);
            } else if (native.match(entry).hasMatch()) {
                occupied.insert(0);
            }
        }
    }
    for (int index = 0; index < 100000; ++index) {
        if (occupied.contains(index)) continue;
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

struct HostCaptureName {
    QStringList targets;
    QString stem;
    QString error;
    bool reserved = false;
};

// Use a stable, per-destination namespace shared by the GUI and the hardware
// utility. In particular, a dedicated hardware-test folder must not advance
// the counter for a user's normal capture destination.
inline QString hostCaptureStatePath(const QString &captureRoot)
{
    if (captureRoot.isEmpty()) return {};
    QString normalized = QDir(captureRoot).canonicalPath();
    if (normalized.isEmpty()) normalized = QDir(captureRoot).absolutePath();
#ifdef Q_OS_WIN
    normalized = normalized.toCaseFolded();
#endif
    const auto hash = QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha256).toHex();
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (base.isEmpty()) return {};
    return QDir(base).filePath(QStringLiteral("AstroSony/capture-numbers/%1.txt").arg(QString::fromLatin1(hash)));
}

// Sony's computer-only transfer callback may supply a session-relative name.
// Reserve one persistent host number for the complete capture (not per file).
// The caller must still exclusively copy the files and verify their contents.
// A failed copy may leave a gap; a number is deliberately never reused.
inline HostCaptureName hostCaptureTargetPaths(const QStringList &sources, const QString &destination,
                                             const QString &captureRoot, const QString &stateFile,
                                             CaptureFrameType type)
{
    HostCaptureName result;
    if (sources.isEmpty() || destination.isEmpty() || captureRoot.isEmpty() || stateFile.isEmpty()) {
        result.error = QStringLiteral("Invalid host filename allocation parameters.");
        return result;
    }
    static const QRegularExpression numberedStem(QStringLiteral("^(.*?)(\\d+)$"));
    const QString originalStem = QFileInfo(sources.first()).completeBaseName();
    const auto match = numberedStem.match(originalStem);
    bool validNumber = false;
    const qint64 sdkNumber = match.captured(2).toLongLong(&validNumber);
    for (const QString &source : sources) {
        const QFileInfo info(source);
        if (info.completeBaseName() != originalStem || info.suffix().isEmpty()) {
            result.error = QStringLiteral("The transferred files do not have a common numbered stem.");
            return result;
        }
    }
    if (!match.hasMatch() || !validNumber || sdkNumber < 0 || match.captured(1).isEmpty()) {
        // Preserve camera-provided naming schemes without a numeric suffix.
        // They still get the ordinary no-overwrite collision protection.
        result.stem = originalStem;
        result.targets = captureTargetPaths(sources, destination, type);
        if (result.targets.size() != sources.size())
            result.error = QStringLiteral("Could not allocate capture filenames.");
        return result;
    }
    if (!QDir().mkpath(QFileInfo(stateFile).absolutePath())) {
        result.error = QStringLiteral("Could not create the host filename state directory.");
        return result;
    }
    QLockFile lock(stateFile + QStringLiteral(".lock"));
    lock.setStaleLockTime(0);
    if (!lock.tryLock(5000)) {
        result.error = QStringLiteral("Could not lock the host filename counter.");
        return result;
    }
    qint64 last = 0;
    QFile state(stateFile);
    if (state.exists()) {
        if (!state.open(QIODevice::ReadOnly)) {
            result.error = QStringLiteral("Could not read the host filename counter.");
            return result;
        }
        bool valid = false;
        last = QString::fromLatin1(state.readAll().trimmed()).toLongLong(&valid);
        if (!valid || last < 0 || state.error() != QFileDevice::NoError) {
            result.error = QStringLiteral("The host filename counter is invalid.");
            return result;
        }
        state.close(); // Windows cannot replace a file held open for reading.
    }
    // Include all dates and frame types, including originals and previous
    // collision suffixes. Do not follow directory symlinks.
    const QRegularExpression existing(QStringLiteral("^%1(\\d+)(?:_[^.]+)?\\.[^.]+$")
                                          .arg(QRegularExpression::escape(match.captured(1))),
                                      QRegularExpression::CaseInsensitiveOption);
    QDirIterator files(captureRoot, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (files.hasNext()) {
        files.next();
        // INDI stages inside its recovery root. Only earlier originals count.
        if (sources.contains(files.filePath())) continue;
        const auto fileMatch = existing.match(files.fileName());
        bool valid = false;
        const qint64 found = fileMatch.captured(1).toLongLong(&valid);
        if (valid) last = qMax(last, found);
    }
    if (last == std::numeric_limits<qint64>::max()) {
        result.error = QStringLiteral("The host filename counter is exhausted.");
        return result;
    }
    const qint64 number = qMax(sdkNumber, last + 1);
    result.stem = match.captured(1) + QStringLiteral("%1").arg(number, match.captured(2).size(), 10, QLatin1Char('0'));
    QStringList syntheticSources;
    for (const QString &source : sources)
        syntheticSources.append(result.stem + QLatin1Char('.') + QFileInfo(source).suffix());
    result.targets = captureTargetPaths(syntheticSources, destination, type);
    if (result.targets.size() != sources.size()) {
        result.error = QStringLiteral("Could not allocate host capture filenames.");
        result.targets.clear();
        return result;
    }
    QSaveFile saved(stateFile);
    const QByteArray reservation = QByteArray::number(number) + '\n';
    if (!saved.open(QIODevice::WriteOnly)
        || saved.write(reservation) != reservation.size() || !saved.commit()) {
        result.targets.clear();
        result.error = QStringLiteral("Could not persist the host filename counter.");
    } else result.reserved = true;
    return result;
}

} // namespace AstroSony
