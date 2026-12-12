#include "core/sonymedia.h"
#include "core/sonymediasession.h"

#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

extern "C" __declspec(dllimport) void FakeReset();
extern "C" __declspec(dllimport) void FakeMediaImage(const unsigned char *, int);
extern "C" __declspec(dllimport) void FakeMediaError(int);
extern "C" __declspec(dllimport) void FakeMediaDownBehavior(int, int);
extern "C" __declspec(dllimport) void FakeMediaUpError(int);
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
    void pairedFilesUseExposureDateAndCollisionSuffix();
    void incompleteTransferKeepsOriginal();
    void bulbTimingAndCancellation();
    void bulbDisconnectReleases();
    void failedFinalizationRetainsSource();
    void failedDownAttemptsRelease();
    void bulbIncludesDownLatency();
    void bulbDiagnosticsAndTransferCompletion();
    void overlappingCaptureIsRejectedSeparately();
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
    QVERIFY(QDir(session.pendingStagingDirectory()).exists());
    QCOMPARE(FakeMediaDown(), 1);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    QTest::qWait(100);
    QCOMPARE(FakeMediaDown(), 1);
    QCOMPARE(FakeMediaUp(), 1);
    session.capture(1, tmp.path());
    QCOMPARE(FakeMediaDown(), 1);
    QFile raw(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("image.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    session.capture(1, tmp.path());
    QVERIFY(QDir(session.pendingStagingDirectory()).exists());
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
    QCOMPARE(state.last().at(0).toBool(), false);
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
    const QString path = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("image.jpeg"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    const auto bytes = jpeg();
    QVERIFY(!bytes.isEmpty());
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
    session.transferCompleted(path, 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(state.count(), 2, 1000);
    QCOMPARE(state.last().at(0).toBool(), false);
    QCOMPARE(images.count(), 0);
    session.stopForDisconnect();
}

void TestSonyMedia::pairedFilesUseExposureDateAndCollisionSuffix()
{
    QTemporaryDir tmp;
    QDate now(2025, 12, 31);
    AstroSony::SonyMediaSession session(nullptr, [&now] { return now; });
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    const QString oldDirectory = tmp.filePath(QStringLiteral("2025-12-31"));
    QVERIFY(QDir().mkpath(oldDirectory));
    QFile old(QDir(oldDirectory).filePath(QStringLiteral("DSC01262.ARW")));
    QVERIFY(old.open(QIODevice::WriteOnly));
    QCOMPARE(old.write("old"), 3);
    old.close();
    session.capture(1, tmp.path(), {QStringLiteral("arw"), QStringLiteral("jpg")});
    const auto staging = session.pendingStagingDirectory();
    const auto addFile = [&staging](const QString &name, const QByteArray &contents) {
        QFile file(QDir(staging).filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
    };
    QVERIFY(addFile(QStringLiteral("DSC01262.ARW"), "raw bytes"));
    QVERIFY(addFile(QStringLiteral("DSC01262.JPG"), jpeg()));
    // The transfer and completion can occur on the following local day.
    now = QDate(2026, 1, 1);
    session.transferCompleted(QDir(staging).filePath(QStringLiteral("DSC01262.JPG")), 0xffffffffu);
    QCOMPARE(outcome.count(), 0);
    session.transferCompleted(QDir(staging).filePath(QStringLiteral("DSC01262.ARW")), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), true);
    QVERIFY(QFileInfo::exists(QDir(oldDirectory).filePath(QStringLiteral("DSC01262_1.ARW"))));
    QVERIFY(QFileInfo::exists(QDir(oldDirectory).filePath(QStringLiteral("DSC01262_1.JPG"))));
    QVERIFY(!QDir(staging).exists());
    QVERIFY(old.open(QIODevice::ReadOnly));
    QCOMPARE(old.readAll(), QByteArray("old"));
    QFile actual(QDir(oldDirectory).filePath(QStringLiteral("DSC01262_1.ARW")));
    QVERIFY(actual.open(QIODevice::ReadOnly));
    QCOMPARE(actual.readAll(), QByteArray("raw bytes"));
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1000);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    const auto second = session.pendingStagingDirectory();
    QFile raw(QDir(second).filePath(QStringLiteral("DSC01263.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("next"), 4);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 2, 1000);
    QVERIFY(QFileInfo::exists(tmp.filePath(QStringLiteral("2026-01-01/DSC01263.ARW"))));
    session.stopForDisconnect();
}

void TestSonyMedia::incompleteTransferKeepsOriginal()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, tmp.path(), {QStringLiteral("arw"), QStringLiteral("jpg")});
    const auto staging = session.pendingStagingDirectory();
    QFile raw(QDir(staging).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("recoverable"), 11);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QCOMPARE(outcome.count(), 0);
    session.stopForDisconnect();
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("recoverable"));
}

void TestSonyMedia::bulbTimingAndCancellation()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy progress(&session, &AstroSony::SonyMediaSession::exposureProgress);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 500, true);
    QCOMPARE(FakeMediaDown(), 1);
    QVERIFY(session.bulbActive());
    QTest::qWait(120);
    QCOMPARE(FakeMediaUp(), 0);
    QVERIFY(progress.count() >= 1);
    session.cancelCapture();
    QCOMPARE(FakeMediaUp(), 1);
    QVERIFY(!session.bulbActive());
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 1);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 200, true);
    QCOMPARE(FakeMediaDown(), 1); // Unknown camera state requires a disconnect.
    session.stopForDisconnect();
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 200, true);
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 2, 1500);
    QVERIFY(!session.bulbActive());
    session.stopForDisconnect();
}

void TestSonyMedia::bulbDisconnectReleases()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 60000, true);
    session.stopForDisconnect();
    QCOMPARE(FakeMediaUp(), 1);
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 0);
    QTest::qWait(150);
    QCOMPARE(FakeMediaUp(), 1);
}

void TestSonyMedia::failedFinalizationRetainsSource()
{
    QTemporaryDir tmp;
    const QString destination = tmp.filePath(QStringLiteral("destination"));
    QVERIFY(QDir().mkpath(destination));
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    session.capture(1, destination, {QStringLiteral("arw")});
    const QString source = QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW"));
    QFile raw(source);
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("recoverable"), 11);
    raw.close();
    QVERIFY(QDir().rmdir(destination));
    QFile blocker(destination);
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    QCOMPARE(blocker.write("existing"), 8);
    blocker.close();
    session.transferCompleted(source, 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), false);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    QCOMPARE(raw.readAll(), QByteArray("recoverable"));
    QVERIFY(blocker.open(QIODevice::ReadOnly));
    QCOMPARE(blocker.readAll(), QByteArray("existing"));
    session.stopForDisconnect();
}

void TestSonyMedia::failedDownAttemptsRelease()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy diagnostics(&session, &AstroSony::SonyMediaSession::diagnosticMessage);
    QSignalSpy reset(&session, &AstroSony::SonyMediaSession::captureNeedsReset);
    FakeMediaDownBehavior(SCRSDK::CrError_Connect_Disconnected, 0);
    FakeMediaUpError(SCRSDK::CrError_Connect_Disconnected);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 1000, true);
    QCOMPARE(FakeMediaDown(), 1);
    QCOMPARE(FakeMediaUp(), 1);
    QCOMPARE(outcome.count(), 1);
    QCOMPARE(outcome.first().first().toBool(), false);
    QCOMPARE(reset.count(), 1);
    QVERIFY(diagnostics.count() >= 6);
    bool downLogged = false, upLogged = false;
    for (const auto &record : diagnostics) {
        downLogged |= record.first().toString().contains(QStringLiteral("Down"));
        upLogged |= record.first().toString().contains(QStringLiteral("Up"));
    }
    QVERIFY(downLogged);
    QVERIFY(upLogged);
    session.stopForDisconnect();
}

void TestSonyMedia::bulbDiagnosticsAndTransferCompletion()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy diagnostics(&session, &AstroSony::SonyMediaSession::diagnosticMessage);
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    const auto hasMessage = [&diagnostics](const QString &fragment) {
        for (const auto &record : diagnostics) {
            if (record.first().toString().contains(fragment)) return true;
        }
        return false;
    };

    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 100, true);
    auto *timeout = session.findChild<QTimer *>(QStringLiteral("sonyCaptureTimeout"));
    QVERIFY(timeout);
    QCOMPARE(timeout->interval(), 120200); // Exposure, possible in-camera dark frame, transfer allowance.
    QTRY_COMPARE_WITH_TIMEOUT(FakeMediaUp(), 1, 1500);
    QCOMPARE(outcome.count(), 0); // An accepted Up alone never proves transfer completion.
    QVERIFY(hasMessage(QStringLiteral("requested duration: 100 ms")));
    QVERIFY(hasMessage(QStringLiteral("exposure start")));
    QVERIFY(hasMessage(QStringLiteral("shutter Down returned 0x00000000")));
    QVERIFY(hasMessage(QStringLiteral("shutter Up returned 0x00000000")));
    QVERIFY(hasMessage(QStringLiteral("command interval")));
    QVERIFY(!hasMessage(QStringLiteral("transfer complete")));

    QFile raw(QDir(session.pendingStagingDirectory()).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("raw"), 3);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QCOMPARE(outcome.count(), 1);
    QVERIFY(outcome.first().first().toBool());
    QVERIFY(hasMessage(QStringLiteral("transfer callback received")));
    QVERIFY(hasMessage(QStringLiteral("transfer complete")));

    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 600000, true);
    QCOMPARE(timeout->interval(), 1320000);
    session.cancelCapture();
    QVERIFY(hasMessage(QStringLiteral("cancellation requested")));
    QCOMPARE(outcome.count(), 2);
    QVERIFY(!outcome.last().first().toBool());
    session.stopForDisconnect();
}

void TestSonyMedia::bulbIncludesDownLatency()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy progress(&session, &AstroSony::SonyMediaSession::exposureProgress);
    FakeMediaDownBehavior(0, 400);
    QElapsedTimer clock;
    clock.start();
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 600, true);
    QCOMPARE(FakeMediaUp(), 0);
    QVERIFY(!progress.isEmpty());
    QVERIFY(progress.first().at(0).toLongLong() >= 350);
    QTest::qWait(350);
    QCOMPARE(FakeMediaUp(), 1);
    QVERIFY(clock.elapsed() >= 600);
    session.stopForDisconnect();

    // If the synchronous SDK call itself exceeds the duration, Up is sent
    // as soon as that call returns, not after an additional full duration.
    FakeMediaDownBehavior(0, 200);
    session.capture(1, tmp.path(), {QStringLiteral("arw")}, 100, true);
    QCOMPARE(FakeMediaUp(), 2);
    session.stopForDisconnect();
}

void TestSonyMedia::overlappingCaptureIsRejectedSeparately()
{
    QTemporaryDir tmp;
    AstroSony::SonyMediaSession session;
    QSignalSpy outcome(&session, &AstroSony::SonyMediaSession::captureOutcome);
    QSignalSpy rejected(&session, &AstroSony::SonyMediaSession::captureRejected);
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    const auto staging = session.pendingStagingDirectory();
    session.capture(1, tmp.path(), {QStringLiteral("arw")});
    QCOMPARE(rejected.count(), 1);
    QCOMPARE(outcome.count(), 0);
    QCOMPARE(FakeMediaDown(), 1);
    QFile raw(QDir(staging).filePath(QStringLiteral("DSC00001.ARW")));
    QVERIFY(raw.open(QIODevice::WriteOnly));
    QCOMPARE(raw.write("image"), 5);
    raw.close();
    session.transferCompleted(raw.fileName(), 0xffffffffu);
    QTRY_COMPARE_WITH_TIMEOUT(outcome.count(), 1, 1000);
    QCOMPARE(outcome.first().first().toBool(), true);
    session.stopForDisconnect();
}

QTEST_GUILESS_MAIN(TestSonyMedia)
#include "test_sonymedia.moc"
