#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>

#include <optional>

// Sony SDK wire values, kept separate from the proprietary headers so that
// conversion can be tested without a camera or the SDK runtime.
namespace AstroSony::SonyPropertyValues {

enum class Kind { Shutter, Iso, Aperture, Exposure, Focus, FileType, ImageQuality, Battery, StorageDestination, LiveViewQuality };

QString format(Kind kind, quint64 value);

// Decode the SDK's native-endian array buffer. Unknown, malformed, and range
// types return no choices; a range's endpoints are not a list of choices.
QList<quint64> decodeChoices(quint32 dataType, const QByteArray &bytes);

// Resolve only an unambiguous displayed camera-supported choice.
std::optional<quint64> findChoice(Kind kind, const QList<quint64> &values,
                                  const QString &displayValue);

} // namespace AstroSony::SonyPropertyValues
