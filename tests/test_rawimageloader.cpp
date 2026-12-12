#include "core/rawimageloader.h"

#include <QFile>
#include <QCryptographicHash>
#include <QSignalSpy>
#include <QtTest>

using namespace AstroSony;

class RawImageLoaderTest : public QObject {
    Q_OBJECT
private slots:
    void missingFileFails();
    void cancelSuppressesCompletion();
    void realCameraFixture();
};

void RawImageLoaderTest::missingFileFails()
{
    RawImageLoader loader;
    QSignalSpy errors(&loader, &RawImageLoader::failed);
    QSignalSpy images(&loader, &RawImageLoader::ready);
    loader.load(QStringLiteral("a-file-that-does-not-exist.ARW"));
    QTRY_COMPARE_WITH_TIMEOUT(errors.size(), 1, 10000);
    QCOMPARE(images.size(), 0);
    QVERIFY(!errors.first().at(1).toString().isEmpty());
}

void RawImageLoaderTest::cancelSuppressesCompletion()
{
    RawImageLoader loader;
    QSignalSpy errors(&loader, &RawImageLoader::failed);
    QSignalSpy images(&loader, &RawImageLoader::ready);
    loader.load(QStringLiteral("a-file-that-does-not-exist.ARW"));
    loader.cancel();
    QTest::qWait(150);
    QCOMPARE(errors.size(), 0);
    QCOMPARE(images.size(), 0);
}

void RawImageLoaderTest::realCameraFixture()
{
    const QString path = qEnvironmentVariable("ASTROSONY_RAW_TEST_FILE");
    if (path.isEmpty()) QSKIP("Set ASTROSONY_RAW_TEST_FILE to an actual RAW file for integration testing");
    if (!RawImageLoader::available()) QSKIP("LibRaw is not configured");
    QVERIFY(QFile::exists(path));
    QFile original(path);
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCryptographicHash before(QCryptographicHash::Sha256);
    QVERIFY(before.addData(&original));
    const QByteArray originalHash = before.result();
    original.close();
    RawImageLoader loader;
    QSignalSpy images(&loader, &RawImageLoader::ready);
    QSignalSpy errors(&loader, &RawImageLoader::failed);
    loader.load(path);
    QTRY_VERIFY_WITH_TIMEOUT(!images.isEmpty() || !errors.isEmpty(), 60000);
    if (!errors.isEmpty()) QFAIL(qPrintable(errors.first().at(1).toString()));
    const auto frame = qvariant_cast<RawFramePtr>(images.first().at(0));
    QVERIFY(frame);
    QVERIFY(frame->width > 5000);
    QVERIFY(frame->height > 3000);
    QCOMPARE(frame->pixels.size(), qsizetype(frame->width) * frame->height);
    QCOMPARE(frame->cfa.size(), 4);
    QVERIFY(frame->whiteLevel > frame->blackLevel);
    qInfo() << "Visible sensor mosaic:" << frame->width << 'x' << frame->height;
    qInfo() << "LibRaw image metadata: model" << frame->cameraModel
            << "ISO" << frame->isoSpeed << "exposure seconds" << frame->exposureSeconds;
    QVERIFY(original.open(QIODevice::ReadOnly));
    QCryptographicHash after(QCryptographicHash::Sha256);
    QVERIFY(after.addData(&original));
    QCOMPARE(after.result(), originalHash);
}

QTEST_GUILESS_MAIN(RawImageLoaderTest)
#include "test_rawimageloader.moc"
