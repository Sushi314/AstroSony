#include <QProcess>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>
#include <fitsio.h>
#include <libraw/libraw.h>
#include "../src/core/sonylease.h"

class IndiTest final : public QObject {
    Q_OBJECT
    QTemporaryDir data;
    QProcess server;
    QTcpSocket socket;
    QByteArray input;

    void send(const QByteArray &xml)
    {
        socket.write(xml);
        socket.flush();
    }

    void select(const QByteArray &property, const QByteArray &choice)
    {
        send("<newSwitchVector device='AstroSony' name='" + property +
             "'><oneSwitch name='" + choice + "'>On</oneSwitch></newSwitchVector>");
    }

    void expose(const QByteArray &duration)
    {
        send("<newNumberVector device='AstroSony' name='CCD_EXPOSURE'>"
             "<oneNumber name='CCD_EXPOSURE_VALUE'>" + duration + "</oneNumber></newNumberVector>");
    }

    // Consume complete vectors. Avoid reparsing a multi-megabyte BLOB on
    // every socket read. Keep subsequent properties for the next assertion.
    QByteArray next(const QByteArray &tag, const QByteArray &name, const QByteArray &state = {})
    {
        QElapsedTimer time;
        time.start();
        const QByteArray end = "</" + tag + ">";
        qsizetype offset = 0;
        while (time.elapsed() < 18000) {
            const auto pos = input.indexOf(end, offset);
            if (pos >= 0) {
                const auto start = input.lastIndexOf("<" + tag, pos);
                const auto packet = input.mid(start, pos - start + end.size());
                input.remove(0, pos + end.size());
                offset = 0;
                auto header = packet.left(packet.indexOf('>'));
                header.replace('"', '\'');
                if (header.contains("name='" + name + "'") &&
                    (state.isEmpty() || header.contains("state='" + state + "'"))) return packet;
                continue;
            }
            offset = qMax<qsizetype>(0, input.size() - end.size());
            if (socket.state() != QAbstractSocket::ConnectedState) break;
            if (socket.bytesAvailable() || socket.waitForReadyRead(300)) input += socket.readAll();
        }
        qWarning() << name << input.right(1200) << server.readAllStandardError().right(1200);
        return {};
    }

    void checkImage(QByteArray packet, const QByteArray &path)
    {
        QVERIFY(packet.contains(".fits"));
        auto start = packet.indexOf('>', packet.indexOf("<oneBLOB")) + 1;
        auto bytes = QByteArray::fromBase64(packet.mid(start, packet.indexOf("</oneBLOB>") - start));
        packet.clear();
        QVERIFY(bytes.startsWith("SIMPLE"));
        void *ptr = bytes.data();
        size_t size = bytes.size();
        fitsfile *f = nullptr;
        int status = 0;
        QCOMPARE(fits_open_memfile(&f, "received", READONLY, &ptr, &size, 0, nullptr, &status), 0);
        long axes[3] = {};
        int bits = 0, dim = 0;
        QCOMPARE(fits_get_img_param(f, 3, &bits, &dim, axes, &status), 0);
        double seconds = 0;
        QCOMPARE(fits_read_key(f, TDOUBLE, "EXPTIME", &seconds, nullptr, &status), 0);
        QCOMPARE(seconds, 0.125);
        if (path.isEmpty()) {
            QCOMPARE(bits, 8);
            QCOMPARE(dim, 3);
            QCOMPARE(axes[0], 7008);
            QCOMPARE(axes[1], 4672);
            QCOMPARE(axes[2], 3);
            QVERIFY(!bytes.left(2880).contains("BAYERPAT"));
            unsigned char value = 0;
            QCOMPARE(fits_read_img(f, TBYTE, 1, 1, nullptr, &value, nullptr, &status), 0);
            QCOMPARE(int(value), 255);
        } else {
            LibRaw raw;
            QCOMPARE(raw.open_file(path.constData()), 0);
            QCOMPARE(raw.unpack(), 0);
            auto &s = raw.imgdata.sizes;
            QCOMPARE(bits, 16);
            QCOMPARE(dim, 2);
            QCOMPARE(axes[0], s.width);
            QCOMPARE(axes[1], s.height);
            char pattern[FLEN_VALUE] = {};
            QCOMPARE(fits_read_key(f, TSTRING, "BAYERPAT", pattern, nullptr, &status), 0);
            QCOMPARE(QByteArray(pattern), "RGGB");
            QList<ushort> line(s.width);
            for (int y = 0; y < s.height; ++y) {
                auto *original = raw.imgdata.rawdata.raw_image + (s.top_margin + y) * s.raw_pitch / 2 + s.left_margin;
                QCOMPARE(fits_read_img(f, TUSHORT, 1L + y * s.width, s.width, nullptr, line.data(), nullptr, &status), 0);
                QVERIFY(std::equal(line.begin(), line.end(), original));
            }
        }
        QCOMPARE(fits_close_file(f, &status), 0);
    }

private slots:
    void driverEof()
    {
        // indiserver can close stdin without an explicit DISCONNECT. Check
        // the driver process itself so a crash in teardown cannot be hidden
        // by the server exiting or restarting it.
        QVERIFY(data.isValid());
        QProcess child;
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("HOME", data.path());
        env.insert("XDG_STATE_HOME", data.path());
        env.insert("INDIDEV", "AstroSony");
        child.setProcessEnvironment(env);
        child.start(QCoreApplication::applicationDirPath() + "/indi_test_driver");
        QVERIFY(child.waitForStarted());
        child.write("<getProperties version='1.7'/>\n");
        child.closeWriteChannel();
        QVERIFY(child.waitForFinished(5000));
        QVERIFY(child.readAllStandardOutput().contains("DRIVER_INFO"));
        // INDI can return a nonzero exit code for EOF.
        QCOMPARE(child.exitStatus(), QProcess::NormalExit);
    }

    void transport()
    {
        QVERIFY(data.isValid());
        QTcpServer port;
        QVERIFY(port.listen(QHostAddress::LocalHost));
        const auto number = port.serverPort();
        port.close();
        auto env = QProcessEnvironment::systemEnvironment();
        env.insert("HOME", data.path());
        env.insert("XDG_DATA_HOME", data.path());
        env.insert("XDG_STATE_HOME", data.path());
        server.setProcessEnvironment(env);
        server.start("indiserver", {"-r","0","-p",QString::number(number),"-u",data.filePath("indi"),
                                    QCoreApplication::applicationDirPath() + "/indi_test_driver"});
        QVERIFY(server.waitForStarted());
        for (int i = 0; i < 40 && socket.state() != QAbstractSocket::ConnectedState; ++i) {
            QTest::qWait(50);
            socket.connectToHost(QHostAddress::LocalHost, number);
            socket.waitForConnected(200);
        }
        QVERIFY(socket.state() == QAbstractSocket::ConnectedState);
        send("<getProperties version='1.7'/><enableBLOB device='AstroSony'>Also</enableBLOB>");
        QVERIFY(next("defTextVector", "DRIVER_INFO").contains("DRIVER_INTERFACE"));
        AstroSony::SonyLease otherProcess;
        const QString fakeId = "sony-usb:002a:00000000:010203";
        QVERIFY(otherProcess.acquire(fakeId).isEmpty());
        select("CONNECTION", "CONNECT");
        QVERIFY(next("setSwitchVector", "CONNECTION", "Alert").contains("already in use"));
        otherProcess.release();
        select("CONNECTION", "CONNECT");
        QVERIFY(next("setSwitchVector", "CONNECTION", "Busy").contains("Searching"));
        QVERIFY(next("setSwitchVector", "CONNECTION", "Busy").contains("Connecting"));
        QVERIFY(!next("setSwitchVector", "CONNECTION", "Ok").isEmpty());
        QVERIFY(next("defNumberVector", "CCD_EXPOSURE").contains("CCD_EXPOSURE_VALUE"));
        QVERIFY(next("defSwitchVector", "CCD_ISO").contains("1600"));
        QVERIFY(next("defSwitchVector", "CCD_CAPTURE_FORMAT").contains("RAW"));
        QVERIFY(next("defNumberVector", "CCD_INFO").contains("7028"));
        QVERIFY(next("defTextVector", "CCD_CFA").contains("RGGB"));
        QFile trace(data.filePath("indi_astrosony/driver.log"));
        QVERIFY(trace.open(QIODevice::ReadOnly));
        const auto log = trace.readAll();
        qsizetype cursor = 0;
        for (const auto *step : {"CONNECTION request CONNECT", "Sony Init() returned true",
                                 "Sony EnumCameraObjects() returned CrError_None", "already in use",
                                 "CONNECTION request CONNECT", "Sony Connect() returned CrError_None",
                                 "Sony OnConnected:", "CONNECTION Ok CONNECT=On", "Sony GetDeviceProperties()"}) {
            cursor = log.indexOf(step, cursor);
            QVERIFY2(cursor >= 0, log.constData());
            ++cursor;
        }
        QVERIFY(otherProcess.acquire(fakeId).contains("already in use"));
        expose("0.2");
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Alert").isEmpty());
        select("CCD_ISO", "1600");
        QVERIFY(!next("setSwitchVector", "CCD_ISO", "Ok").isEmpty());
        const auto path = qgetenv("ASTROSONY_TEST_ARW");
        const QDir recovery(data.filePath("indi_astrosony/capture-staging"));
        QFile prior(recovery.filePath("AstroSony-legacy/DSC00001.ARW"));
        if (path.isEmpty()) {
            select("CCD_CAPTURE_FORMAT", "JPEG");
            QVERIFY(!next("setSwitchVector", "CCD_CAPTURE_FORMAT", "Ok").isEmpty());
        } else {
            QVERIFY(recovery.mkpath("AstroSony-legacy"));
            QVERIFY(prior.open(QIODevice::WriteOnly | QIODevice::NewOnly));
            QCOMPARE(prior.write("previous"), 8);
            prior.close();
        }
        const auto beforeCapture = QDate::currentDate();
        expose("0.125");
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Busy").isEmpty());
        checkImage(next("setBLOBVector", "CCD1", "Ok"), path);
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Ok").isEmpty());
        QDirIterator originals(recovery.path(), {"*_Light.ARW","*_Light.JPG"}, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(originals.hasNext());
        const auto original = originals.next();
        QVERIFY(!originals.hasNext());
        QVERIFY(QFileInfo(original).size() > 0);
        const QFileInfo saved(original);
        QCOMPARE(saved.fileName(), path.isEmpty() ? QString("DSC00001_Light.JPG") : QString("DSC00002_Light.ARW"));
        QCOMPARE(saved.dir().absolutePath(), recovery.filePath(saved.dir().dirName()));
        const auto date = QDate::fromString(saved.dir().dirName(), Qt::ISODate);
        QVERIFY(date == beforeCapture || date == QDate::currentDate());
        const auto captureLog = trace.readAll();
        for (const auto *step : {"INDI SetSaveInfo", "INDI transfer verification read", "INDI retained original:", "decoded,",
                                 "FITS generated", "IDSetBLOB returned", "CCD_EXPOSURE Ok",
                                 "Automatic cleanup skipped"})
            QVERIFY2(captureLog.contains(step), captureLog.constData());
        QVERIFY(captureLog.contains(original.toUtf8()));
        if (!path.isEmpty()) {
            QVERIFY(prior.open(QIODevice::ReadOnly));
            QCOMPARE(prior.readAll(), QByteArray("previous"));
            QFile src(QString::fromUtf8(path)), retained(original);
            QCryptographicHash before(QCryptographicHash::Sha256), after(QCryptographicHash::Sha256);
            QVERIFY(src.open(QIODevice::ReadOnly) && before.addData(&src));
            QVERIFY(retained.open(QIODevice::ReadOnly) && after.addData(&retained));
            QCOMPARE(before.result(), after.result());
        }
        if (path.isEmpty()) {
            select("CCD_FRAME_TYPE", "FRAME_DARK");
            QVERIFY(!next("setSwitchVector", "CCD_FRAME_TYPE", "Ok").isEmpty());
            expose("1");
            QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Busy").isEmpty());
            QVERIFY(next("setBLOBVector", "CCD1", "Ok").contains(".fits"));
            QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Ok").isEmpty());
            QDirIterator dark(recovery.path(), {"DSC00002_Dark.JPG"}, QDir::Files, QDirIterator::Subdirectories);
            QVERIFY(dark.hasNext());
            QVERIFY(QFileInfo::exists(original));
            QVERIFY(recovery.entryList({"AstroSony-*"}, QDir::Dirs).isEmpty());
        }
        select("CONNECTION", "DISCONNECT");
        QVERIFY(!next("setSwitchVector", "CONNECTION", "Idle").isEmpty());
        QTRY_VERIFY(otherProcess.acquire(fakeId).isEmpty());
        otherProcess.release();
        select("CONNECTION", "CONNECT");
        QVERIFY(!next("setSwitchVector", "CONNECTION", "Ok").isEmpty());
        QVERIFY(next("defNumberVector", "CCD_INFO").contains("CCD_PIXEL_SIZE"));
        expose("5");
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Busy").isEmpty());
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Busy").isEmpty());
        select("CCD_ABORT_EXPOSURE", "ABORT");
        QVERIFY(!next("setNumberVector", "CCD_EXPOSURE", "Idle").isEmpty());
        QVERIFY(!next("setSwitchVector", "CCD_ABORT_EXPOSURE", "Ok").isEmpty());
    }
    void cleanupTestCase()
    {
        socket.close();
        server.terminate();
        if (!server.waitForFinished(3000)) server.kill();
    }
};

QTEST_GUILESS_MAIN(IndiTest)
#include "test_indi.moc"
