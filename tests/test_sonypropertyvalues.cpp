#include "core/sonypropertyvalues.h"

#include <QtTest>

#include <cstring>

using namespace AstroSony::SonyPropertyValues;

class SonyPropertyValuesTest : public QObject {
    Q_OBJECT
private slots:
    void shutterNotation();
    void isoAndAperture();
    void otherProperties();
    void decodesSupportedValues();
    void onlyMatchesUnambiguousChoices();
};

void SonyPropertyValuesTest::shutterNotation()
{
    QCOMPARE(format(Kind::Shutter, 0), QStringLiteral("BULB"));
    QCOMPARE(format(Kind::Shutter, (1U << 16) | 125), QStringLiteral("1/125"));
    QCOMPARE(format(Kind::Shutter, (10U << 16) | 600), QStringLiteral("1/60"));
    QCOMPARE(format(Kind::Shutter, (1U << 16) | 4), QStringLiteral("1/4"));
    QCOMPARE(format(Kind::Shutter, (1U << 16) | 3), QStringLiteral("1/3"));
    QCOMPARE(format(Kind::Shutter, (1U << 16) | 2), QStringLiteral("0.5 s"));
    QCOMPARE(format(Kind::Shutter, (4U << 16) | 5), QStringLiteral("0.8 s"));
    QCOMPARE(format(Kind::Shutter, (3U << 16) | 5), QStringLiteral("0.6 s"));
    QCOMPARE(format(Kind::Shutter, (2U << 16) | 5), QStringLiteral("0.4 s"));
    QCOMPARE(format(Kind::Shutter, (8U << 16) | 10), QStringLiteral("0.8 s"));
    QCOMPARE(format(Kind::Shutter, (13U << 16) | 10), QStringLiteral("1.3 s"));
    QCOMPARE(format(Kind::Shutter, (30U << 16) | 1), QStringLiteral("30 s"));
    QCOMPARE(format(Kind::Shutter, 0xffffffffU), QStringLiteral("Unavailable"));
    QCOMPARE(format(Kind::Shutter, 1U << 16), QStringLiteral("Unavailable"));
}

void SonyPropertyValuesTest::isoAndAperture()
{
    QCOMPARE(format(Kind::Iso, 0xffffffU), QStringLiteral("Auto"));
    QCOMPARE(format(Kind::Iso, 320), QStringLiteral("320"));
    QCOMPARE(format(Kind::Iso, 0x10000064U), QStringLiteral("100 (extended)"));
    QCOMPARE(format(Kind::Iso, 0x01000140U), QStringLiteral("320 (multi-frame NR)"));
    QCOMPARE(format(Kind::Aperture, 280), QStringLiteral("f/2.8"));
    QCOMPARE(format(Kind::Aperture, 105), QStringLiteral("f/1.05"));
    QCOMPARE(format(Kind::Aperture, 0xffffU), QStringLiteral("Unavailable"));
    QCOMPARE(format(Kind::Aperture, 0xfffeU), QStringLiteral("Unavailable"));
}

void SonyPropertyValuesTest::otherProperties()
{
    QCOMPARE(format(Kind::Exposure, 1), QStringLiteral("Manual"));
    QCOMPARE(format(Kind::Focus, 1), QStringLiteral("MF"));
    QCOMPARE(format(Kind::FileType, 3), QStringLiteral("RAW + JPEG"));
    QCOMPARE(format(Kind::ImageQuality, 3), QStringLiteral("Fine"));
    QCOMPARE(format(Kind::Battery, 73), QStringLiteral("73%"));
    QCOMPARE(format(Kind::Battery, 0xffffU), QStringLiteral("Unavailable"));
    QCOMPARE(format(Kind::StorageDestination, 1), QStringLiteral("Computer only"));
    QCOMPARE(format(Kind::StorageDestination, 2), QStringLiteral("Camera only"));
    QCOMPARE(format(Kind::StorageDestination, 3), QStringLiteral("Computer + Camera"));
    QCOMPARE(format(Kind::LiveViewQuality, 0), QStringLiteral("Low"));
    QCOMPARE(format(Kind::LiveViewQuality, 1), QStringLiteral("High"));
    QVERIFY(!findChoice(Kind::LiveViewQuality, {0}, QStringLiteral("High")).has_value());
}

void SonyPropertyValuesTest::decodesSupportedValues()
{
    const quint32 source[] = { 100, 400, 0xffffffU };
    const QByteArray bytes(reinterpret_cast<const char *>(source), sizeof(source));
    QCOMPARE(decodeChoices(0x2003U, bytes), (QList<quint64>{100, 400, 0xffffffU}));
    QVERIFY(decodeChoices(0x4003U, bytes).isEmpty());
    QVERIFY(decodeChoices(0x2003U, bytes.left(3)).isEmpty());
    QVERIFY(decodeChoices(0xffffU, bytes).isEmpty());
    const qint16 signedValues[] = {-1, 1};
    const QByteArray signedBytes(reinterpret_cast<const char *>(signedValues), sizeof(signedValues));
    QCOMPARE(decodeChoices(0x3002U, signedBytes), (QList<quint64>{quint64(-1), 1}));
}

void SonyPropertyValuesTest::onlyMatchesUnambiguousChoices()
{
    const QList<quint64> values = { (1U << 16) | 125, (1U << 16) | 60 };
    QVERIFY(findChoice(Kind::Shutter, values, QStringLiteral("1/125")).has_value());
    QVERIFY(!findChoice(Kind::Shutter, values, QStringLiteral("1/4")).has_value());
    QVERIFY(!findChoice(Kind::Aperture, {0xfffeU, 0xffffU}, QStringLiteral("Unavailable")).has_value());
    QCOMPARE(findChoice(Kind::StorageDestination, {1, 2, 3}, QStringLiteral("Camera only")).value_or(99), quint64(2));
    QVERIFY(!findChoice(Kind::StorageDestination, {1, 3}, QStringLiteral("Camera only")));
    QCOMPARE(findChoice(Kind::LiveViewQuality, {0, 1}, QStringLiteral("High")).value_or(99), quint64(1));
}

QTEST_APPLESS_MAIN(SonyPropertyValuesTest)
#include "test_sonypropertyvalues.moc"
