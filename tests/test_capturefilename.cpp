#include "core/capturefilename.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

class TestCaptureFilename : public QObject {
    Q_OBJECT
private slots:
    void frameTypes_data();
    void frameTypes();
    void pairUsesSameCollisionSuffix();
    void rejectsAmbiguousOrInvalidInputs();
};

void TestCaptureFilename::frameTypes_data()
{
    QTest::addColumn<int>("type");
    QTest::addColumn<QString>("name");
    QTest::newRow("light") << int(AstroSony::CaptureFrameType::Light) << QStringLiteral("DSC01288_Light.ARW");
    QTest::newRow("dark") << int(AstroSony::CaptureFrameType::Dark) << QStringLiteral("DSC01288_Dark.ARW");
    QTest::newRow("flat") << int(AstroSony::CaptureFrameType::Flat) << QStringLiteral("DSC01288_Flat.ARW");
    QTest::newRow("bias") << int(AstroSony::CaptureFrameType::Bias) << QStringLiteral("DSC01288_Bias.ARW");
    QTest::newRow("dark flat") << int(AstroSony::CaptureFrameType::DarkFlat) << QStringLiteral("DSC01288_DarkFlat.ARW");
}

void TestCaptureFilename::frameTypes()
{
    QFETCH(int, type);
    QFETCH(QString, name);
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto paths = AstroSony::captureTargetPaths({QStringLiteral("DSC01288.ARW")}, tmp.path(),
                                                     AstroSony::CaptureFrameType(type));
    QCOMPARE(paths, QStringList{tmp.filePath(name)});
}

void TestCaptureFilename::pairUsesSameCollisionSuffix()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QFile existing(tmp.filePath(QStringLiteral("DSC01288_Dark.ARW")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    QCOMPARE(existing.write("original"), 8);
    existing.close();
    const auto paths = AstroSony::captureTargetPaths(
        {QStringLiteral("DSC01288.ARW"), QStringLiteral("DSC01288.JPG")}, tmp.path(),
        AstroSony::CaptureFrameType::Dark);
    QCOMPARE(paths, (QStringList{tmp.filePath(QStringLiteral("DSC01288_Dark_1.ARW")),
                                  tmp.filePath(QStringLiteral("DSC01288_Dark_1.JPG"))}));
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("original"));
}

void TestCaptureFilename::rejectsAmbiguousOrInvalidInputs()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QVERIFY(AstroSony::captureTargetPaths({}, tmp.path(), AstroSony::CaptureFrameType::Light).isEmpty());
    QVERIFY(AstroSony::captureTargetPaths({QStringLiteral("DSC.ARW")}, tmp.path(),
                                          static_cast<AstroSony::CaptureFrameType>(99)).isEmpty());
    QVERIFY(AstroSony::captureTargetPaths({QStringLiteral("DSC")}, tmp.path(),
                                          AstroSony::CaptureFrameType::Light).isEmpty());
    QVERIFY(AstroSony::captureTargetPaths({QStringLiteral("first/DSC.ARW"), QStringLiteral("second/DSC.ARW")},
                                          tmp.path(), AstroSony::CaptureFrameType::Light).isEmpty());
}

QTEST_MAIN(TestCaptureFilename)
#include "test_capturefilename.moc"
