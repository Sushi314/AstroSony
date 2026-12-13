#include "sonypropertyvalues.h"

#include <cstring>
#include <numeric>

namespace AstroSony::SonyPropertyValues {
namespace {

QString unknown(quint64 value)
{
    return QStringLiteral("Unknown (0x%1)").arg(value, 0, 16);
}

QString shutter(quint32 value)
{
    if (value == 0)
        return QStringLiteral("BULB");
    if (value == 0xffffffffU)
        return QStringLiteral("Unavailable");
    quint32 numerator = value >> 16;
    quint32 denominator = value & 0xffffU;
    if (!numerator || !denominator)
        return QStringLiteral("Unavailable");
    const auto divisor = std::gcd(numerator, denominator);
    numerator /= divisor;
    denominator /= divisor;
    // Sony presents the longer fractional steps (0.4 s and above) as
    // decimal seconds. Keep faster exposures as conventional fractions.
    if (quint64(numerator) * 5 < quint64(denominator) * 2)
        return QStringLiteral("%1/%2").arg(numerator).arg(denominator);
    return QStringLiteral("%1 s").arg(QString::number(double(numerator) / denominator, 'g', 8));
}

QString iso(quint32 value)
{
    const auto sensitivity = value & 0xffffffU;
    const auto mode = (value >> 24) & 0xfU;
    const auto extension = value >> 28;
    QString text = sensitivity == 0xffffffU ? QStringLiteral("Auto") : QString::number(sensitivity);
    if (extension == 1)
        text += QStringLiteral(" (extended)");
    else if (extension)
        text += QStringLiteral(" (extension %1)").arg(extension);
    if (mode == 1)
        text += QStringLiteral(" (multi-frame NR)");
    else if (mode == 2)
        text += QStringLiteral(" (multi-frame NR high)");
    else if (mode)
        text += QStringLiteral(" (mode %1)").arg(mode);
    return text;
}

} // namespace

QString format(Kind kind, quint64 value)
{
    switch (kind) {
    case Kind::Shutter: return shutter(static_cast<quint32>(value));
    case Kind::Iso: return iso(static_cast<quint32>(value));
    case Kind::Aperture:
        if (value == 0xfffdU) return QStringLiteral("Iris closed");
        if (value >= 0xfffeU || value == 0) return QStringLiteral("Unavailable");
        return QStringLiteral("f/%1").arg(QString::number(double(value) / 100, 'f', value % 10 ? 2 : 1));
    case Kind::Exposure:
        switch (value) {
        case 1: return QStringLiteral("Manual");
        case 2: return QStringLiteral("Program auto");
        case 3: return QStringLiteral("Aperture priority");
        case 4: return QStringLiteral("Shutter priority");
        case 0x8000: return QStringLiteral("Auto");
        case 0x8001: return QStringLiteral("Auto+");
        default: return unknown(value);
        }
    case Kind::Focus:
        switch (value) {
        case 1: return QStringLiteral("MF");
        case 2: return QStringLiteral("AF-S");
        case 3: return QStringLiteral("AF-C");
        case 4: return QStringLiteral("AF-A");
        case 5: return QStringLiteral("AF-D");
        case 6: return QStringLiteral("DMF");
        case 7: return QStringLiteral("PF");
        default: return unknown(value);
        }
    case Kind::FileType:
        switch (value) {
        case 1: return QStringLiteral("JPEG");
        case 2: return QStringLiteral("RAW");
        case 3: return QStringLiteral("RAW + JPEG");
        case 4: return QStringLiteral("RAW + HEIF");
        case 5: return QStringLiteral("HEIF");
        default: return unknown(value);
        }
    case Kind::ImageQuality:
        switch (value) {
        case 1: return QStringLiteral("Light");
        case 2: return QStringLiteral("Standard");
        case 3: return QStringLiteral("Fine");
        case 4: return QStringLiteral("Extra fine");
        default: return unknown(value);
        }
    case Kind::Battery:
        return value <= 100 ? QStringLiteral("%1%").arg(value) : QStringLiteral("Unavailable");
    case Kind::StorageDestination:
        switch (value) {
        case 1: return QStringLiteral("Computer only");
        case 2: return QStringLiteral("Camera only");
        case 3: return QStringLiteral("Computer + Camera");
        default: return unknown(value);
        }
    case Kind::LiveViewQuality:
        switch (value) {
        case 0: return QStringLiteral("Low");
        case 1: return QStringLiteral("High");
        default: return unknown(value);
        }
    }
    return unknown(value);
}

QList<quint64> decodeChoices(quint32 dataType, const QByteArray &bytes)
{
    // Array and signed flags are defined by CrDataType. Reject ranges and
    // custom/string types: their bytes have a different interpretation.
    if (dataType & ~quint32(0x300f)) return {};
    const quint32 widthCode = dataType & 0xf;
    if (widthCode < 1 || widthCode > 4) return {};
    const qsizetype width = qsizetype(1) << (widthCode - 1);
    if (bytes.size() % width) return {};
    QList<quint64> result;
    for (qsizetype offset = 0; offset < bytes.size(); offset += width) {
        quint64 value = 0;
        // Match the SDK sample's native-endian typed loads, without unaligned access.
        switch (width) {
        case 1: { quint8 x; std::memcpy(&x, bytes.constData() + offset, 1); value = x; break; }
        case 2: { quint16 x; std::memcpy(&x, bytes.constData() + offset, 2); value = x; break; }
        case 4: { quint32 x; std::memcpy(&x, bytes.constData() + offset, 4); value = x; break; }
        case 8: { quint64 x; std::memcpy(&x, bytes.constData() + offset, 8); value = x; break; }
        }
        if ((dataType & 0x1000U) && width < 8 && (value & (quint64(1) << (width * 8 - 1))))
            value |= ~quint64(0) << (width * 8);
        result.append(value);
    }
    return result;
}

std::optional<quint64> findChoice(Kind kind, const QList<quint64> &values, const QString &displayValue)
{
    if (displayValue == QStringLiteral("Unavailable")) return std::nullopt;
    std::optional<quint64> match;
    for (auto value : values) {
        if (format(kind, value) != displayValue) continue;
        if (match && *match != value) return std::nullopt;
        match = value;
    }
    return match;
}

} // namespace AstroSony::SonyPropertyValues
