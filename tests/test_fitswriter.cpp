#include "core/fitswriter.h"
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#ifdef ASTROSONY_HAS_CFITSIO
#include <fitsio.h>
#endif

using namespace AstroSony;
class FitsWriterTest : public QObject {
    Q_OBJECT
private slots:
    void writeAndVerify();
    void refusesOverwrite();
    void omitsUnavailableMetadata();
    void limitsPendingConversions();
    void optionalCameraRaw();
};

void FitsWriterTest::writeAndVerify()
{
    if (!FitsWriter::available()) QSKIP("CFITSIO is not configured");
#ifdef ASTROSONY_HAS_CFITSIO
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("sensor.fits");
    auto frame = QSharedPointer<RawFrame>::create();
    frame->width = 4; frame->height = 2;
    frame->pixels = {0, 1, 32767, 32768, 65535, 7, 9000, 42};
    frame->cfa = QByteArray::fromRawData("\0\1\3\2", 4);
    frame->colourDescription = QByteArray("RGBG", 4);
    FitsMetadata metadata;
    metadata.exposureSeconds = 31.0;
    metadata.iso = 800;
    metadata.observationUtc = QDateTime::fromString("2026-12-11T19:05:00Z", Qt::ISODate);
    metadata.camera = "ILCE-7M4";
    FitsWriter writer;
    QSignalSpy done(&writer, &FitsWriter::completed);
    QSignalSpy error(&writer, &FitsWriter::failed);
    writer.write(frame, path, metadata);
    QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty() || !error.isEmpty(), 5000);
    QVERIFY2(error.isEmpty(), error.isEmpty() ? "" : qPrintable(error.first().at(1).toString()));
    QCOMPARE(done.size(), 1);
    fitsfile *file = nullptr;
    int status = 0, dimensions = 0, bitpix = 0, anyNull = 0;
    long axes[2]{};
    fits_open_diskfile(&file, QFile::encodeName(path).constData(), READONLY, &status);
    fits_get_img_dim(file, &dimensions, &status);
    fits_get_img_size(file, 2, axes, &status);
    fits_get_img_equivtype(file, &bitpix, &status);
    quint16 actual[8]{};
    fits_read_img(file, TUSHORT, 1, 8, nullptr, actual, &anyNull, &status);
    char pattern[FLEN_VALUE]{}, timestamp[FLEN_VALUE]{}, model[FLEN_VALUE]{};
    int iso = 0;
    double exposure = 0;
    fits_read_key(file, TSTRING, "BAYERPAT", pattern, nullptr, &status);
    fits_read_key(file, TSTRING, "DATE-OBS", timestamp, nullptr, &status);
    fits_read_key(file, TSTRING, "INSTRUME", model, nullptr, &status);
    fits_read_key(file, TINT, "ISOSPEED", &iso, nullptr, &status);
    fits_read_key(file, TDOUBLE, "EXPTIME", &exposure, nullptr, &status);
    fits_close_file(file, &status);
    QCOMPARE(status, 0);
    QCOMPARE(dimensions, 2);
    QCOMPARE(axes[0], 4);
    QCOMPARE(axes[1], 2);
    QCOMPARE(bitpix, USHORT_IMG);
    for (int i = 0; i < 8; ++i) QCOMPARE(actual[i], frame->pixels[i]);
    QCOMPARE(QByteArray(pattern), QByteArray("RGGB"));
    QCOMPARE(QByteArray(model), QByteArray("ILCE-7M4"));
    QVERIFY(QByteArray(timestamp).startsWith("2026-12-11T19:05:00"));
    QCOMPARE(iso, 800);
    QCOMPARE(exposure, 31.0);
#endif
}

void FitsWriterTest::refusesOverwrite()
{
    if (!FitsWriter::available()) QSKIP("CFITSIO is not configured");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto path = dir.filePath("existing.fits");
    QFile existing(path);
    QVERIFY(existing.open(QIODevice::WriteOnly));
    QCOMPARE(existing.write("preserve"), 8);
    existing.close();
    auto frame = QSharedPointer<RawFrame>::create();
    frame->width = 1; frame->height = 1; frame->pixels = {42};
    FitsWriter writer;
    QSignalSpy errors(&writer, &FitsWriter::failed);
    writer.write(frame, path);
    QTRY_COMPARE_WITH_TIMEOUT(errors.size(), 1, 5000);
    QVERIFY(existing.open(QIODevice::ReadOnly));
    QCOMPARE(existing.readAll(), QByteArray("preserve"));
}

void FitsWriterTest::omitsUnavailableMetadata()
{
    if (!FitsWriter::available()) QSKIP("CFITSIO is not configured");
#ifdef ASTROSONY_HAS_CFITSIO
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto frame = QSharedPointer<RawFrame>::create();
    frame->width = 1; frame->height = 1; frame->pixels = {9};
    FitsWriter writer;
    QSignalSpy done(&writer, &FitsWriter::completed);
    QSignalSpy error(&writer, &FitsWriter::failed);
    const auto path = dir.filePath("without-metadata.fits");
    writer.write(frame, path);
    QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty() || !error.isEmpty(), 5000);
    QVERIFY2(error.isEmpty(), error.isEmpty() ? "" : qPrintable(error.first().at(1).toString()));
    fitsfile *file = nullptr;
    int status = 0;
    fits_open_diskfile(&file, QFile::encodeName(path).constData(), READONLY, &status);
    QCOMPARE(status, 0);
    char value[FLEN_VALUE]{};
    for (const char *key : {"EXPTIME", "ISOSPEED", "DATE-OBS", "INSTRUME", "BAYERPAT"}) {
        fits_read_key(file, TSTRING, key, value, nullptr, &status);
        QCOMPARE(status, KEY_NO_EXIST);
        status = 0;
    }
    fits_close_file(file, &status);
    QCOMPARE(status, 0);
#endif
}

void FitsWriterTest::optionalCameraRaw()
{
    if (!FitsWriter::available() || !RawImageLoader::available()) QSKIP("LibRaw and CFITSIO are required");
    const QString rawPath = qEnvironmentVariable("ASTROSONY_RAW_TEST_FILE");
    if (rawPath.isEmpty()) QSKIP("Set ASTROSONY_RAW_TEST_FILE to a local ARW fixture for a full-resolution readback");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    RawImageLoader loader;
    QSignalSpy loaded(&loader, &RawImageLoader::ready);
    QSignalSpy errors(&loader, &RawImageLoader::failed);
    loader.load(rawPath);
    QTRY_VERIFY_WITH_TIMEOUT(!loaded.isEmpty() || !errors.isEmpty(), 60000);
    QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().at(1).toString()));
    const auto frame = qvariant_cast<RawFramePtr>(loaded.first().first());
    QVERIFY(frame && frame->width > 1 && frame->height > 1);
    FitsWriter writer;
    QSignalSpy done(&writer, &FitsWriter::completed);
    QSignalSpy failed(&writer, &FitsWriter::failed);
    writer.write(frame, dir.filePath("camera.fits"));
    QTRY_VERIFY_WITH_TIMEOUT(!done.isEmpty() || !failed.isEmpty(), 60000);
    QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().at(1).toString()));
    QCOMPARE(done.size(), 1); // The writer compares every sample before emitting completed.
}

void FitsWriterTest::limitsPendingConversions()
{
    if (!FitsWriter::available()) QSKIP("CFITSIO is not configured");
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    auto frame = QSharedPointer<RawFrame>::create();
    frame->width = 1; frame->height = 1; frame->pixels = {42};
    FitsWriter writer;
    QSignalSpy done(&writer, &FitsWriter::completed);
    QSignalSpy failed(&writer, &FitsWriter::failed);
    writer.write(frame, dir.filePath("first.fits"));
    writer.write(frame, dir.filePath("second.fits"));
    QCOMPARE(failed.size(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(done.size(), 1, 5000);
    QVERIFY(!QFile::exists(dir.filePath("second.fits")));
}

QTEST_GUILESS_MAIN(FitsWriterTest)
#include "test_fitswriter.moc"
