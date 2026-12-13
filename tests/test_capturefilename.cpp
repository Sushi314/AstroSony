#include "core/capturefilename.h"

#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

class TestCaptureFilename : public QObject {
    Q_OBJECT
private slots:
    void frameTypes_data();
    void frameTypes();
    void pairUsesSameCollisionSuffix();
    void testImageReservesSharedStem();
    void unrelatedImagesCannotFormFalsePairs();
    void nativeImageNameReservesSharedStem();
    void rejectsAmbiguousOrInvalidInputs();
    void hostNumberingSurvivesRestartAndReconnect();
    void hostNumberingAccountsForAllDatesAndFrameTypes();
    void hostNumberingPreservesAdvancingSdkNames();
    void hostNumberingRejectsUnusableStateAndAmbiguousPairs();
    void unnumberedSdkNameUsesCollisionProtection();
    void hostNumberingAcrossProcesses();
    void hostNumberingProcessChild();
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
    QTest::newRow("test image") << int(AstroSony::CaptureFrameType::TestImage) << QStringLiteral("DSC01288_TestImage.ARW");
}

void TestCaptureFilename::testImageReservesSharedStem()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QFile existing(tmp.filePath(QStringLiteral("DSC01288_TestImage.JPG")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.write("original");
    existing.close();
    const auto pair = AstroSony::captureTargetPaths(
        {QStringLiteral("DSC01288.ARW"), QStringLiteral("DSC01288.JPG")}, tmp.path(),
        AstroSony::CaptureFrameType::TestImage);
    QCOMPARE(pair, (QStringList{tmp.filePath(QStringLiteral("DSC01288_TestImage_1.ARW")),
                                tmp.filePath(QStringLiteral("DSC01288_TestImage_1.JPG"))}));
    QCOMPARE(AstroSony::captureTargetPaths({QStringLiteral("DSC01288.ARW")}, tmp.path(),
                                           AstroSony::CaptureFrameType::Light),
             QStringList{tmp.filePath(QStringLiteral("DSC01288_Light_1.ARW"))});
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("original"));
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

void TestCaptureFilename::unrelatedImagesCannotFormFalsePairs()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QFile existing(tmp.filePath(QStringLiteral("DSC01316_Light.JPG")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.write("first capture");
    existing.close();
    const QStringList arw{QStringLiteral("DSC01316.ARW")};
    const auto sameFrame = AstroSony::captureTargetPaths(arw, tmp.path(), AstroSony::CaptureFrameType::Light);
    QCOMPARE(sameFrame, QStringList{tmp.filePath(QStringLiteral("DSC01316_Light_1.ARW"))});
    const auto otherFrame = AstroSony::captureTargetPaths(arw, tmp.path(), AstroSony::CaptureFrameType::Dark);
    QCOMPARE(otherFrame, QStringList{tmp.filePath(QStringLiteral("DSC01316_Dark_1.ARW"))});
    QFile other(tmp.filePath(QStringLiteral("dsc01316_DarkFlat_1.jpeg")));
    QVERIFY(other.open(QIODevice::WriteOnly));
    other.close();
    const auto pair = AstroSony::captureTargetPaths(
        {QStringLiteral("DSC01316.ARW"), QStringLiteral("DSC01316.JPG")},
        tmp.path(), AstroSony::CaptureFrameType::Flat);
    QCOMPARE(pair, (QStringList{tmp.filePath(QStringLiteral("DSC01316_Flat_2.ARW")),
                               tmp.filePath(QStringLiteral("DSC01316_Flat_2.JPG"))}));
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("first capture"));
}

void TestCaptureFilename::nativeImageNameReservesSharedStem()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    QFile native(tmp.filePath(QStringLiteral("DSC00005.JPG")));
    QVERIFY(native.open(QIODevice::WriteOnly));
    native.close();
    QCOMPARE(AstroSony::captureTargetPaths({QStringLiteral("DSC00005.ARW")}, tmp.path(),
                                         AstroSony::CaptureFrameType::Bias),
             QStringList{tmp.filePath(QStringLiteral("DSC00005_Bias_1.ARW"))});
    QCOMPARE(AstroSony::captureTargetPaths({QStringLiteral("DSC00006.ARW")}, tmp.path(),
                                         AstroSony::CaptureFrameType::Bias),
             QStringList{tmp.filePath(QStringLiteral("DSC00006_Bias.ARW"))});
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

void TestCaptureFilename::hostNumberingSurvivesRestartAndReconnect()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("2026-12-13"))));
    const QString date = root.filePath(QStringLiteral("2026-12-13"));
    const QString state = root.filePath(QStringLiteral("state/counter"));
    const QStringList pair{QStringLiteral("DSC00001.ARW"), QStringLiteral("DSC00001.JPG")};
    const auto first = AstroSony::hostCaptureTargetPaths(pair, date, root.path(), state,
                                                         AstroSony::CaptureFrameType::Light);
    QVERIFY2(first.error.isEmpty(), qPrintable(first.error));
    QCOMPARE(first.targets, (QStringList{date + QStringLiteral("/DSC00001_Light.ARW"),
                                         date + QStringLiteral("/DSC00001_Light.JPG")}));
    // Recreating the caller and receiving the same SDK name after reconnect
    // must use the persisted reservation, even before any image is copied.
    const auto second = AstroSony::hostCaptureTargetPaths(pair, date, root.path(), state,
                                                          AstroSony::CaptureFrameType::Dark);
    QVERIFY2(second.error.isEmpty(), qPrintable(second.error));
    QCOMPARE(second.targets, (QStringList{date + QStringLiteral("/DSC00002_Dark.ARW"),
                                          date + QStringLiteral("/DSC00002_Dark.JPG")}));
}

void TestCaptureFilename::hostNumberingAccountsForAllDatesAndFrameTypes()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("2026-12-12"))));
    QVERIFY(QDir().mkpath(root.filePath(QStringLiteral("2026-12-13"))));
    QFile old(root.filePath(QStringLiteral("2026-12-12/DSC01295_Dark_2.ARW")));
    QVERIFY(old.open(QIODevice::WriteOnly));
    old.write("original");
    old.close();
    const QString date = root.filePath(QStringLiteral("2026-12-13"));
    const auto result = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC00001.ARW")}, date,
        root.path(), root.filePath(QStringLiteral("counter")), AstroSony::CaptureFrameType::Flat);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QCOMPARE(result.targets, QStringList{date + QStringLiteral("/DSC01296_Flat.ARW")});
    QVERIFY(old.open(QIODevice::ReadOnly));
    QCOMPARE(old.readAll(), QByteArray("original"));
}

void TestCaptureFilename::hostNumberingPreservesAdvancingSdkNames()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString state = root.filePath(QStringLiteral("state/counter"));
    const auto first = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC01295.ARW")}, root.path(),
        root.path(), state, AstroSony::CaptureFrameType::Light);
    QVERIFY2(first.error.isEmpty(), qPrintable(first.error));
    QCOMPARE(first.stem, QStringLiteral("DSC01295"));
    const auto second = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC01296.ARW")}, root.path(),
        root.path(), state, AstroSony::CaptureFrameType::Bias);
    QVERIFY2(second.error.isEmpty(), qPrintable(second.error));
    QCOMPARE(second.stem, QStringLiteral("DSC01296"));
    const auto reset = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC00001.ARW")}, root.path(),
        root.path(), state, AstroSony::CaptureFrameType::DarkFlat);
    QVERIFY2(reset.error.isEmpty(), qPrintable(reset.error));
    QCOMPARE(reset.stem, QStringLiteral("DSC01297"));
}

void TestCaptureFilename::hostNumberingRejectsUnusableStateAndAmbiguousPairs()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString state = root.filePath(QStringLiteral("counter"));
    auto bad = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC00001.ARW"), QStringLiteral("DSC00002.JPG")},
        root.path(), root.path(), state, AstroSony::CaptureFrameType::Light);
    QVERIFY(!bad.error.isEmpty());
    QVERIFY(!QFileInfo::exists(state));
    QFile invalid(state);
    QVERIFY(invalid.open(QIODevice::WriteOnly));
    invalid.write("not a number");
    invalid.close();
    bad = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC00001.ARW")}, root.path(), root.path(), state,
        AstroSony::CaptureFrameType::Light);
    QVERIFY(!bad.error.isEmpty());
    QVERIFY(bad.targets.isEmpty());
}

void TestCaptureFilename::unnumberedSdkNameUsesCollisionProtection()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QFile existing(root.filePath(QStringLiteral("CUSTOM_Light.ARW")));
    QVERIFY(existing.open(QIODevice::WriteOnly));
    existing.close();
    const auto result = AstroSony::hostCaptureTargetPaths({QStringLiteral("CUSTOM.ARW")}, root.path(),
        root.path(), root.filePath(QStringLiteral("counter")), AstroSony::CaptureFrameType::Light);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    QVERIFY(!result.reserved);
    QCOMPARE(result.targets, QStringList{root.filePath(QStringLiteral("CUSTOM_Light_1.ARW"))});
}

void TestCaptureFilename::hostNumberingAcrossProcesses()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QStandardPaths::setTestModeEnabled(true);
    const QString state = AstroSony::hostCaptureStatePath(root.path());
    QVERIFY(!state.isEmpty());
    for (const auto &step : {qMakePair(QStringLiteral("AstroSony"), 1),
                             qMakePair(QStringLiteral("hardware-test"), 2)}) {
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("ASTROSONY_TEST_CAPTURE_ROOT"), root.path());
        env.insert(QStringLiteral("ASTROSONY_TEST_APP_NAME"), step.first);
        env.insert(QStringLiteral("ASTROSONY_TEST_EXPECT_NUMBER"), QString::number(step.second));
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationFilePath(), {QStringLiteral("hostNumberingProcessChild")});
        QVERIFY2(child.waitForFinished(30000), qPrintable(child.errorString()));
        QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0,
                 child.readAllStandardOutput().constData());
    }
    QVERIFY(QFile::remove(state));
}

void TestCaptureFilename::hostNumberingProcessChild()
{
    const QString root = qEnvironmentVariable("ASTROSONY_TEST_CAPTURE_ROOT");
    if (root.isEmpty()) QSKIP("Run only as the isolated process in the restart regression.");
    QStandardPaths::setTestModeEnabled(true);
    QCoreApplication::setApplicationName(qEnvironmentVariable("ASTROSONY_TEST_APP_NAME"));
    const auto result = AstroSony::hostCaptureTargetPaths({QStringLiteral("DSC00001.ARW")}, root, root,
        AstroSony::hostCaptureStatePath(root), AstroSony::CaptureFrameType::Light);
    QVERIFY2(result.error.isEmpty(), qPrintable(result.error));
    const int number = qEnvironmentVariableIntValue("ASTROSONY_TEST_EXPECT_NUMBER");
    QCOMPARE(result.stem, QStringLiteral("DSC%1").arg(number, 5, 10, QLatin1Char('0')));
}

QTEST_MAIN(TestCaptureFilename)
#include "test_capturefilename.moc"
