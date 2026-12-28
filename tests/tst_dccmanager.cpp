#include "dccmanager.h"
#include "dcctransfer.h"
#include "network.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace ircade;

// A minimal DCC sender: listens, and on connect streams `payload` then closes.
class MockSender : public QObject
{
    Q_OBJECT

public:
    QTcpServer server;
    QByteArray payload;

    bool listen()
    {
        connect(&server, &QTcpServer::newConnection, this, [this] {
            QTcpSocket *sock = server.nextPendingConnection();
            connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
            sock->write(payload);
            sock->flush();
            // Read (and ignore) DCC acks, then close after the payload is sent.
            connect(sock, &QTcpSocket::bytesWritten, sock, [sock](qint64) {
                if (sock->bytesToWrite() == 0)
                    sock->disconnectFromHost();
            });
        });
        return server.listen(QHostAddress::LocalHost);
    }
};

class TestDccManager : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    dcc::Offer sendOffer(quint16 port, const QString &name, quint64 size)
    {
        dcc::Offer o;
        o.type = dcc::Type::Send;
        o.argument = name;
        o.address = QHostAddress(QHostAddress::LocalHost);
        o.port = port;
        o.fileSize = size;
        return o;
    }

private slots:
    void offerIsNotAutoAccepted()
    {
        DccManager mgr(m_dir.path());
        QSignalSpy spy(&mgr, &DccManager::offerReceived);
        const quint64 id = mgr.handleOffer("bad!x@host", "bad",
                                           sendOffer(1234, "../escape.sh", 10));
        QVERIFY(id != 0);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(mgr.rowCount(), 0); // nothing started

        // The offer surfaces the sanitized name, never the traversal string.
        QCOMPARE(spy.at(0).at(3).toString(), QString("escape.sh"));
        QVERIFY(mgr.pendingOffer(id).proposedPath.endsWith("/escape.sh"));
        QVERIFY(!mgr.pendingOffer(id).proposedPath.contains(".."));
    }

    void resolveSavePathStaysInDir()
    {
        DccManager mgr(m_dir.path());
        const QString p = mgr.resolveSavePath("../../../etc/passwd", false, nullptr);
        QVERIFY(p.startsWith(m_dir.path()));
        QVERIFY(p.endsWith("/passwd"));
    }

    void collisionsGetSuffixes()
    {
        DccManager mgr(m_dir.path());
        QVERIFY(QFile(m_dir.filePath("cat.jpg")).open(QIODevice::WriteOnly));
        const QString p = mgr.resolveSavePath("cat.jpg", false, nullptr);
        QCOMPARE(QFileInfo(p).fileName(), QString("cat (1).jpg"));
    }

    void resumeReturnsPartialSize()
    {
        DccManager mgr(m_dir.path());
        QFile f(m_dir.filePath("part.bin"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(500, 'x'));
        f.close();
        quint64 resumeFrom = 0;
        const QString p = mgr.resolveSavePath("part.bin", true, &resumeFrom);
        QCOMPARE(resumeFrom, quint64(500));
        QCOMPARE(QFileInfo(p).fileName(), QString("part.bin")); // same file, will append
    }

    void endToEndDownload()
    {
        MockSender sender;
        const QByteArray payload = QByteArray(8192, 'A') + QByteArray(4096, 'B');
        sender.payload = payload;
        QVERIFY(sender.listen());

        DccManager mgr(m_dir.path());
        const quint64 id = mgr.handleOffer("alice!a@h", "alice",
                                           sendOffer(sender.server.serverPort(),
                                                     "download.bin", payload.size()));
        DccTransfer *transfer = mgr.acceptSend(id, /*resume=*/false);
        QVERIFY(transfer);
        QCOMPARE(mgr.rowCount(), 1);
        transfer->start();

        QVERIFY(QTest::qWaitFor(
            [transfer] { return transfer->state() == DccTransfer::State::Completed; }, 5000));
        QCOMPARE(transfer->transferred(), quint64(payload.size()));

        QFile written(mgr.pendingOffer(id).proposedPath.isEmpty()
                          ? transfer->savePath()
                          : transfer->savePath());
        QVERIFY(written.open(QIODevice::ReadOnly));
        QCOMPARE(written.readAll(), payload);
        // File is owner-only.
        QVERIFY(!(QFile(transfer->savePath()).permissions() & QFileDevice::ReadGroup));
    }

    void oversizedSenderIsTruncatedToAdvertisedSize()
    {
        MockSender sender;
        sender.payload = QByteArray(10000, 'Z'); // sends more than it advertised
        QVERIFY(sender.listen());

        DccManager mgr(m_dir.path());
        const quint64 id = mgr.handleOffer("m!m@h", "m",
                                           sendOffer(sender.server.serverPort(),
                                                     "capped.bin", 4096));
        DccTransfer *transfer = mgr.acceptSend(id, false);
        transfer->start();
        QVERIFY(QTest::qWaitFor(
            [transfer] { return transfer->state() == DccTransfer::State::Completed; }, 5000));

        QCOMPARE(transfer->transferred(), quint64(4096));
        QFile written(transfer->savePath());
        QVERIFY(written.open(QIODevice::ReadOnly));
        QCOMPARE(written.size(), qint64(4096)); // never wrote the extra bytes
    }

    void declineLeavesNoTrace()
    {
        DccManager mgr(m_dir.path());
        const quint64 id =
            mgr.handleOffer("x!x@h", "x", sendOffer(1234, "f.bin", 10));
        mgr.declineOffer(id);
        QVERIFY(!mgr.acceptSend(id, false)); // already gone
        QCOMPARE(mgr.rowCount(), 0);
    }

    void resumeContinuesPartialFile()
    {
        // Pre-seed a partial download, then resume: the sender streams only the
        // remainder and the final file must equal the whole payload.
        const QByteArray whole = QByteArray(4096, 'A') + QByteArray(4096, 'B');
        QFile partial(m_dir.filePath("resume.bin"));
        QVERIFY(partial.open(QIODevice::WriteOnly));
        partial.write(whole.left(4096));
        partial.close();

        MockSender sender;
        sender.payload = whole.mid(4096); // just the rest
        QVERIFY(sender.listen());

        DccManager mgr(m_dir.path());
        const quint64 id = mgr.handleOffer("s!s@h", "s",
                                           sendOffer(sender.server.serverPort(),
                                                     "resume.bin", whole.size()));
        DccTransfer *transfer = mgr.acceptSend(id, /*resume=*/true);
        QVERIFY(transfer);
        QCOMPARE(transfer->transferred(), quint64(4096)); // starts mid-file
        transfer->start();
        QVERIFY(QTest::qWaitFor(
            [transfer] { return transfer->state() == DccTransfer::State::Completed; }, 5000));

        QFile result(transfer->savePath());
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(result.readAll(), whole);
    }

    void outgoingSendRoundTrip()
    {
        // We offer a file; a receiving DccTransfer connects and pulls it, and
        // both sides must agree on the bytes. Exercises the listen/serve path.
        const QByteArray payload = QByteArray(6000, 'Q') + QByteArray(6000, 'R');
        const QString srcPath = m_dir.filePath("source.bin");
        QFile src(srcPath);
        QVERIFY(src.open(QIODevice::WriteOnly));
        src.write(payload);
        src.close();

        DccManager sender(m_dir.filePath("sender-dl"));
        DccTransfer *out = sender.offerFile("receiver", srcPath);
        QVERIFY(out);
        out->start();
        const quint16 port = out->listenPort();
        QVERIFY(port != 0);
        QCOMPARE(out->fileSize(), quint64(payload.size()));

        // Build the receiving side pointed at our listener.
        dcc::Offer offer;
        offer.type = dcc::Type::Send;
        offer.argument = "source.bin";
        offer.address = QHostAddress(QHostAddress::LocalHost);
        offer.port = port;
        offer.fileSize = payload.size();

        const QString destPath = m_dir.filePath("received.bin");
        DccTransfer *in =
            DccTransfer::incomingFrom("sender", offer, destPath, 0, this);
        in->start();

        QVERIFY(QTest::qWaitFor(
            [in] { return in->state() == DccTransfer::State::Completed; }, 5000));
        QVERIFY(QTest::qWaitFor(
            [out] {
                return out->state() == DccTransfer::State::Completed
                    || out->state() == DccTransfer::State::Active;
            },
            5000));

        QFile got(destPath);
        QVERIFY(got.open(QIODevice::ReadOnly));
        QCOMPARE(got.readAll(), payload);
    }

    void offerFileRejectsMissing()
    {
        DccManager mgr(m_dir.path());
        QVERIFY(!mgr.offerFile("bob", m_dir.filePath("does-not-exist.bin")));
    }

    void ignoredSenderOffersAreDropped()
    {
        // Network drops DCC offers from ignored users before they reach the
        // manager (checked here at the manager boundary via Network wiring).
        Network::Config cfg;
        cfg.connection.host = "test";
        cfg.connection.nick = "me";
        cfg.connection.autoReconnect = false;
        Network net(cfg);
        net.addIgnore("troll");

        QSignalSpy spy(&net, &Network::dccOffer);
        net.handleMessage(IrcMessage::parse(
            ":troll!t@h PRIVMSG me :\x01" "DCC SEND evil.exe 3232235777 5000 100\x01"));
        QCOMPARE(spy.count(), 0);

        net.handleMessage(IrcMessage::parse(
            ":friend!f@h PRIVMSG me :\x01" "DCC SEND ok.txt 3232235777 5000 100\x01"));
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_GUILESS_MAIN(TestDccManager)
#include "tst_dccmanager.moc"
