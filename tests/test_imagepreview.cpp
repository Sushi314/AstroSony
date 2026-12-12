#include "core/imagepreview.h"

#include <QBuffer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

using AstroSony::ImagePreview;

namespace {
QByteArray syntheticRaw()
{
    QImage image(8, 6, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "JPEG")) return {};
    QByteArray tiff(38, '\0');
    tiff[0] = 'I'; tiff[1] = 'I';
    qToLittleEndian<quint16>(42, tiff.data() + 2);
    qToLittleEndian<quint32>(8, tiff.data() + 4);
    qToLittleEndian<quint16>(2, tiff.data() + 8);
    qToLittleEndian<quint16>(513, tiff.data() + 10);
    qToLittleEndian<quint16>(4, tiff.data() + 12);
    qToLittleEndian<quint32>(1, tiff.data() + 14);
    qToLittleEndian<quint32>(38, tiff.data() + 18);
    qToLittleEndian<quint16>(514, tiff.data() + 22);
    qToLittleEndian<quint16>(4, tiff.data() + 24);
    qToLittleEndian<quint32>(1, tiff.data() + 26);
    qToLittleEndian<quint32>(jpeg.size(), tiff.data() + 30);
    return tiff + jpeg;
}
}

class ImagePreviewTest : public QObject {
    Q_OBJECT
private slots:
    void embeddedPreviewLeavesRawUnchanged();
    void invalidRawReportsFailure();
    void newerRequestSupersedesOld();
    void optionalSonyRawFixture();
};

void ImagePreviewTest::embeddedPreviewLeavesRawUnchanged()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QByteArray original = syntheticRaw();
    QVERIFY(!original.isEmpty());
    const QString path = dir.filePath(QStringLiteral("DSC00001.ARW"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(original), original.size());
    file.close();
    ImagePreview preview;
    QSignalSpy ready(&preview, &ImagePreview::ready);
    QSignalSpy failed(&preview, &ImagePreview::failed);
    preview.load(path);
    QTRY_COMPARE_WITH_TIMEOUT(ready.size(), 1, 5000);
    QCOMPARE(failed.size(), 0);
    const auto image = qvariant_cast<QImage>(ready.at(0).at(0));
    QCOMPARE(image.size(), QSize(8, 6));
    QCOMPARE(ready.at(0).at(1).toString(), path);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
}

void ImagePreviewTest::invalidRawReportsFailure()
{
    QTemporaryDir dir;
    QFile file(dir.filePath(QStringLiteral("broken.ARW")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("II\x2a\x00\xff\xff\xff\x7f", 8);
    file.close();
    ImagePreview preview;
    QSignalSpy failed(&preview, &ImagePreview::failed);
    preview.load(file.fileName());
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 5000);
    QVERIFY(!failed.at(0).at(1).toString().isEmpty());
}

void ImagePreviewTest::newerRequestSupersedesOld()
{
    ImagePreview preview;
    QSignalSpy failed(&preview, &ImagePreview::failed);
    preview.load(QStringLiteral("missing-one.ARW"));
    preview.load(QStringLiteral("missing-two.ARW"));
    QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 5000);
    QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("missing-two.ARW"));
}

void ImagePreviewTest::optionalSonyRawFixture()
{
    const QString path = qEnvironmentVariable("ASTROSONY_RAW_TEST_FILE");
    if (path.isEmpty()) QSKIP("Set ASTROSONY_RAW_TEST_FILE to test a local ARW file read-only.");
    ImagePreview preview;
    QSignalSpy ready(&preview, &ImagePreview::ready);
    QSignalSpy failed(&preview, &ImagePreview::failed);
    preview.load(path);
    QTRY_VERIFY_WITH_TIMEOUT(!ready.isEmpty() || !failed.isEmpty(), 15000);
    if (!failed.isEmpty()) QFAIL(qPrintable(failed.first().at(1).toString()));
    QVERIFY(!qvariant_cast<QImage>(ready.first().at(0)).isNull());
}

QTEST_GUILESS_MAIN(ImagePreviewTest)
#include "test_imagepreview.moc"
