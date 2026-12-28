#include "ircconnection.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>

using namespace ircade;

// A tiny in-process IRC server speaking just enough of the protocol to
// exercise registration, CAP/SASL negotiation, PING and throttling.
class MockServer : public QObject
{
    Q_OBJECT

public:
    QTcpServer server;
    QTcpSocket *client = nullptr;
    QList<QByteArray> received;
    bool supportsSasl = false;

    bool listen()
    {
        connect(&server, &QTcpServer::newConnection, this, [this] {
            client = server.nextPendingConnection();
            connect(client, &QTcpSocket::readyRead, this, &MockServer::onData);
        });
        return server.listen(QHostAddress::LocalHost);
    }

    void sendLine(const QByteArray &line) { client->write(line + "\r\n"); }

private slots:
    void onData()
    {
        buffer += client->readAll();
        qsizetype nl;
        while ((nl = buffer.indexOf('\n')) >= 0) {
            QByteArray line = buffer.left(nl);
            if (line.endsWith('\r'))
                line.chop(1);
            buffer.remove(0, nl + 1);
            if (!line.isEmpty())
                handle(line);
        }
    }

private:
    void handle(const QByteArray &line)
    {
        received.append(line);
        if (line.startsWith("CAP LS")) {
            sendLine(supportsSasl ? "CAP * LS :multi-prefix server-time sasl=PLAIN"
                                  : "CAP * LS :multi-prefix server-time unwanted-cap");
        } else if (line.startsWith("CAP REQ :")) {
            sendLine("CAP * ACK :" + line.mid(9));
        } else if (line == "AUTHENTICATE PLAIN") {
            sendLine("AUTHENTICATE +");
        } else if (line.startsWith("AUTHENTICATE ") && line != "AUTHENTICATE PLAIN") {
            saslPayload = line.mid(13);
            sendLine(":srv 903 tester :SASL authentication successful");
        } else if (line.startsWith("CAP END")) {
            capEnded = true;
        } else if (line.startsWith("USER ")) {
            gotUser = true;
        } else if (line.startsWith("NICK ")) {
            nick = line.mid(5);
        } else if (line.startsWith("PONG")) {
            // fine
        }
        if (capEnded && gotUser && !nick.isEmpty() && !welcomed) {
            welcomed = true;
            sendLine(":srv 001 " + nick + " :Welcome to the test network, " + nick);
        }
    }

    QByteArray buffer;
    QByteArray nick;
    bool capEnded = false;
    bool gotUser = false;
    bool welcomed = false;

public:
    QByteArray saslPayload;
};

class TestConnection : public QObject
{
    Q_OBJECT

    static IrcConnection::Config config(quint16 port)
    {
        IrcConnection::Config cfg;
        cfg.host = "127.0.0.1";
        cfg.port = port;
        cfg.tls = false; // loopback mock: explicit plaintext opt-in
        cfg.nick = "tester";
        cfg.altNick = "tester2";
        cfg.autoReconnect = false;
        return cfg;
    }

    static bool waitForReady(IrcConnection &conn)
    {
        return QTest::qWaitFor(
            [&conn] { return conn.state() == IrcConnection::State::Ready; }, 5000);
    }

private slots:
    void registersAndNegotiatesCaps()
    {
        MockServer srv;
        QVERIFY(srv.listen());
        IrcConnection conn(config(srv.server.serverPort()));
        conn.open();
        QVERIFY(waitForReady(conn));

        QCOMPARE(conn.nick(), QString("tester"));
        // requested only the intersection of wanted and offered
        QVERIFY(conn.capEnabled("multi-prefix"));
        QVERIFY(conn.capEnabled("server-time"));
        QVERIFY(!conn.capEnabled("unwanted-cap"));

        bool sawCapEnd = false;
        for (const QByteArray &l : std::as_const(srv.received)) {
            QVERIFY2(!l.contains("unwanted-cap"), "requested a cap we don't want");
            if (l == "CAP END")
                sawCapEnd = true;
        }
        QVERIFY(sawCapEnd);
    }

    void pingIsAnsweredAndMessagesFlow()
    {
        MockServer srv;
        QVERIFY(srv.listen());
        IrcConnection conn(config(srv.server.serverPort()));
        conn.open();
        QVERIFY(waitForReady(conn));

        QSignalSpy msgSpy(&conn, &IrcConnection::messageReceived);
        srv.sendLine("PING :12345");
        QVERIFY(QTest::qWaitFor(
            [&srv] {
                for (const QByteArray &l : std::as_const(srv.received))
                    if (l == "PONG :12345" || l == "PONG 12345")
                        return true;
                return false;
            },
            3000));

        srv.sendLine(":alice!a@h PRIVMSG tester :hello");
        QVERIFY(QTest::qWaitFor([&msgSpy] { return !msgSpy.isEmpty(); }, 3000));
        bool found = false;
        for (int i = 0; i < msgSpy.count(); ++i) {
            const auto m = msgSpy.at(i).at(0).value<IrcMessage>();
            if (m.command == QLatin1String("PRIVMSG") && m.trailing() == QLatin1String("hello"))
                found = true;
        }
        QVERIFY(found);
    }

    void saslPlainOnPlaintextIsRefused()
    {
        // security.md §4: PLAIN credentials must never cross a cleartext link.
        MockServer srv;
        srv.supportsSasl = true;
        QVERIFY(srv.listen());
        auto cfg = config(srv.server.serverPort());
        cfg.saslUser = "user";
        cfg.saslPassword = "hunter2";
        IrcConnection conn(cfg);
        conn.open();
        QVERIFY(waitForReady(conn)); // still registers, just without SASL

        QVERIFY(srv.saslPayload.isEmpty());
        for (const QByteArray &l : std::as_const(srv.received))
            QVERIFY2(!l.startsWith("AUTHENTICATE"), "SASL PLAIN attempted over plaintext");
    }

    void outgoingFloodIsThrottled()
    {
        MockServer srv;
        QVERIFY(srv.listen());
        IrcConnection conn(config(srv.server.serverPort()));
        conn.open();
        QVERIFY(waitForReady(conn));
        const int before = int(srv.received.size());

        for (int i = 0; i < 20; ++i) {
            IrcMessage m;
            m.command = QStringLiteral("PRIVMSG");
            m.params = {QStringLiteral("#c"), QStringLiteral("flood %1").arg(i)};
            conn.send(m);
        }
        QTest::qWait(1200);
        const int arrived = int(srv.received.size()) - before;
        QVERIFY2(arrived < 8, qPrintable(QStringLiteral("throttle leaked %1 lines").arg(arrived)));
    }

    void oversizedGarbageDropsConnection()
    {
        MockServer srv;
        QVERIFY(srv.listen());
        IrcConnection conn(config(srv.server.serverPort()));
        conn.open();
        QVERIFY(waitForReady(conn));

        QSignalSpy errSpy(&conn, &IrcConnection::errorOccurred);
        srv.client->write(QByteArray(IrcConnection::MaxReadBuffer + 4096, 'x')); // no newline
        QVERIFY(QTest::qWaitFor(
            [&conn] { return conn.state() == IrcConnection::State::Disconnected; }, 5000));
        QVERIFY(!errSpy.isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestConnection)
#include "tst_connection.moc"
