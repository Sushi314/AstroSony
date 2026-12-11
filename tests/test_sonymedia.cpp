#include "core/sonymedia.h"
#include "core/sonymediasession.h"

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeMediaImage(const unsigned char *, int);
extern "C" __declspec(dllimport) void FakeMediaError(int);
extern "C" __declspec(dllimport) int FakeMediaDown();
extern "C" __declspec(dllimport) int FakeMediaUp();
extern "C" __declspec(dllimport) int FakeMediaSave();

class TestSonyMedia : public QObject {
    Q_OBJECT
private slots:
    void init() { FakeReset(); }
    void readsFrame();
    void preservesSdkErrors();
    void rejectsInvalidDirectory();
    void captureReleasesShutter();
    void disconnectReleasesShutter();
    void timeoutKeepsCaptureLocked();
    void framesAreBounded();
    void transferDoesNotAlterOriginals();
    void jpegExtensionEquivalent();
};

static QByteArray jpeg()
{
    QImage image(4, 4, QImage::Format_RGB32);
    image.fill(Qt::red);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG")) return {};
    return bytes;
}

void TestSonyMedia::readsFrame()
{
    const QByteArray bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    FakeMediaImage(reinterpret_cast<const unsigned char *>(bytes.constData()), static_cast<int>(bytes.size()));
    const auto frame = AstroSony::SonyMedia::readLiveFrame(1);
    QVERIFY(frame.result.ok());
    QCOMPARE(frame.jpeg, bytes);
    QCOMPARE(frame.frameNumber, 1u);
}

void TestSonyMedia::preservesSdkErrors()
{
    FakeMediaError(SCRSDK::CrError_Connect_Disconnected);
    const auto frame = AstroSony::SonyMedia::readLiveFrame(1);
    QVERIFY(!frame.result.ok());
    QCOMPARE(frame.result.sdkError, static_cast<SCRSDK::CrError>(SCRSDK::CrError_Connect_Disconnected));
    QCOMPARE(frame.result.operation, QStringLiteral("GetLiveViewImageInfo"));
}

void TestSonyMedia::rejectsInvalidDirectory()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const auto result = AstroSony::SonyMedia::setSaveDirectory(1, tmp.filePath(QStringLiteral("missing")));
    QVERIFY(!result.ok());
    QVERIFY(!result.problem.isEmpty());
    QCOMPARE(FakeMediaSave(), 0);
}

void TestSonyMedia::captureReleasesShutter()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(FakeMediaSave(), 1);
    QCOMPARE(QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
    QCOMPARE(FakeMediaDown(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QTest::qWait(100);
    QCOMPARE(FakeMediaDown(), 1);
    QCOMPARE(FakeMediaUp(), 1);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    const auto folders = QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QFile raw(QDir(tmp.filePath(folders.first())).filePath(QStringLiteral("image.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    session.capture(1, tmp.path());
    QCOMPARE(QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::disconnectReleasesShutter()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    session.stopForDisconnect();
    QCOMPARE(FakeMediaUp(), 1);
    QTest::qWait(100);
    QCOMPARE(FakeMediaUp(), 1);
}

void TestSonyMedia::timeoutKeepsCaptureLocked()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy state(&session, &AstroSony::SonyMediaSession::captureStateChanged);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 180000);
    auto *timer = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(timer);
    QCOMPARE(timer->interval(), 300000);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QVERIFY(QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection));
    QCOMPARE(state.last().at(0).toBool(), true);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    session.stopForDisconnect();
    QCOMPARE(state.last().at(0).toBool(), false);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::framesAreBounded()
{
    const auto bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    FakeMediaImage(reinterpret_cast<const unsigned char *>(bytes.constData()), static_cast<int>(bytes.size()));
    AstroSony::SonyMediaSession session;
    QSignalSpy spy(&session, &AstroSony::SonyMediaSession::frameReady);
    session.startLiveView(1);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1000);
    QTest::qWait(250);
    QCOMPARE(spy.count(), 1);
    session.acknowledgeFrame();
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 1000);
    session.stopForDisconnect();
}

void TestSonyMedia::transferDoesNotAlterOriginals()
{
    QTemporaryDir tmp;
    const QString path = tmp.filePath(QStringLiteral("test.ARW"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("original"), 8);
    file.close();
    AstroSony::SonyMediaSession session;
    QSignalSpy transferred(&session, &AstroSony::SonyMediaSession::fileTransferred);
    QSignalSpy images(&session, &AstroSony::SonyMediaSession::capturedImageReady);
    session.transferCompleted(path, 0xffffffffu);
    QCOMPARE(transferred.count(), 1);
    QCOMPARE(images.count(), 0);
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("original"));
}

void TestSonyMedia::jpegExtensionEquivalent()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy state(&session, &AstroSony::SonyMediaSession::captureStateChanged);
    QSignalSpy images(&session, &AstroSony::SonyMediaSession::capturedImageReady);
    session.capture(1, tmp.path(), {QStringLiteral(".JPG")});
    QCOMPARE(state.count(), 1);
    const auto folders = QDir(tmp.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    QCOMPARE(folders.size(), 1);
    const QString path = QDir(tmp.filePath(folders.first())).filePath(QStringLiteral("image.jpeg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const auto bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    session.transferCompleted(path, 0xffffffffu);
    QCOMPARE(state.count(), 2);
    QCOMPARE(state.last().at(0).toBool(), false);
    QCOMPARE(images.count(), 1);
    session.stopForDisconnect();
}

QTEST_GUILESS_MAIN(TestSonyMedia)
#include "test_sonymedia.moc"
