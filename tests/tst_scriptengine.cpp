#include "network.h"
#include "scriptengine.h"
#include "userlistmodel.h"

#include <QDir>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace ircade;

// Integration: ScriptEngine against a real (socket-less) Network, driving events
// from injected protocol messages and routing alias commands.
class TestScriptEngine : public QObject
{
    Q_OBJECT

    static Network::Config config()
    {
        Network::Config cfg;
        cfg.name = "test";
        cfg.connection.host = "irc.example.test";
        cfg.connection.nick = "me";
        cfg.connection.autoReconnect = false;
        return cfg;
    }

private slots:
    void onTextEventFiresFromIncomingMessage()
    {
        Network net(config());
        ScriptEngine engine;
        QStringList echoes;
        engine.setEchoSink(
            [&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.loadSource("on *:TEXT:!hi:#:{ echo greeted $nick in $chan }");
        engine.attachNetwork(&net);

        net.handleMessage(IrcMessage::parse(":alice!a@h PRIVMSG #room :!hi"));
        QCOMPARE(echoes, QStringList{"greeted alice in #room"});
    }

    void ownMessagesDoNotFireEvents()
    {
        Network net(config());
        ScriptEngine engine;
        int count = 0;
        engine.setEchoSink([&](Network *, const QString &, const QString &) { ++count; });
        engine.loadSource("on *:TEXT:*:#:{ echo x }");
        engine.attachNetwork(&net);

        net.handleMessage(IrcMessage::parse(":me!u@h PRIVMSG #room :hello"));
        QCOMPARE(count, 0); // our own line is ignored
    }

    void aliasCommandSendsToNetwork()
    {
        Network net(config());
        ScriptEngine engine;
        engine.loadSource("alias shout { msg $1 HELLO $2- }");
        engine.attachNetwork(&net);

        QSignalSpy spy(&net, &Network::_sendRequested);
        const bool handled = engine.runUserCommand(&net, "#chan", "shout #chan there world");
        QVERIFY(handled);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).value<IrcMessage>().serialized().chopped(2),
                 QByteArray("PRIVMSG #chan :HELLO there world"));
    }

    void unknownCommandNotHandled()
    {
        Network net(config());
        ScriptEngine engine;
        engine.attachNetwork(&net);
        QVERIFY(!engine.runUserCommand(&net, "#chan", "join #other"));
    }

    void globalsPersistAcrossRuns()
    {
        Network net(config());
        ScriptEngine engine;
        engine.attachNetwork(&net);
        engine.loadSource("alias remember { set %saved $1- }");
        QSignalSpy spy(&engine, &ScriptEngine::globalsChanged);
        engine.runUserCommand(&net, "", "remember hello world");
        QVERIFY(spy.count() >= 1);
        QCOMPARE(engine.globals().value("saved"), QString("hello world"));
    }

    void haltSuppressesMessageDisplay()
    {
        Network net(config());
        ScriptEngine engine;
        engine.loadSource("on *:TEXT:!secret:#:{ halt }");
        engine.attachNetwork(&net);

        net.handleMessage(IrcMessage::parse(":me!u@h JOIN #room"));
        Buffer *chan = net.findBuffer("#room");
        QSignalSpy lineSpy(chan, &Buffer::lineAppended);

        // The halting message is swallowed…
        net.handleMessage(IrcMessage::parse(":bob!b@h PRIVMSG #room :!secret"));
        QCOMPARE(lineSpy.count(), 0);
        // …but a normal message still displays.
        net.handleMessage(IrcMessage::parse(":bob!b@h PRIVMSG #room :hello"));
        QCOMPARE(lineSpy.count(), 1);
    }

    void haltOnJoinSuppressesLineButKeepsNicklist()
    {
        Network net(config());
        ScriptEngine engine;
        engine.loadSource("on *:JOIN:#:{ halt }");
        engine.attachNetwork(&net);

        net.handleMessage(IrcMessage::parse(":me!u@h JOIN #room"));
        Buffer *chan = net.findBuffer("#room");
        QSignalSpy lineSpy(chan, &Buffer::lineAppended);

        net.handleMessage(IrcMessage::parse(":carol!c@h JOIN #room"));
        QCOMPARE(lineSpy.count(), 0);                 // display suppressed
        QVERIFY(chan->users()->contains("carol"));    // state still tracked
    }

    void timerFiresCommand()
    {
        Network net(config());
        ScriptEngine engine;
        QStringList echoes;
        engine.setEchoSink(
            [&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.attachNetwork(&net);
        // Fire twice, 1s interval (rounded up from 0), then stop.
        engine.runUserCommand(&net, "#chan", "timerx 2 0 echo tick");
        QVERIFY(QTest::qWaitFor([&] { return echoes.size() >= 2; }, 5000));
        const int after = echoes.size();
        QTest::qWait(1200);
        QCOMPARE(echoes.size(), after); // stopped after 2 reps
        QCOMPARE(echoes.at(0), QString("tick"));
    }

    void fileWriteAndReadInSandbox()
    {
        QTemporaryDir sandbox;
        Network net(config());
        ScriptEngine engine(sandbox.path());
        QStringList echoes;
        engine.setEchoSink([&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.attachNetwork(&net);
        engine.loadSource(
            "alias remember { write notes.txt $1- }\n"
            "alias recall { echo lines $lines(notes.txt) first $read(notes.txt,1) }");

        engine.runUserCommand(&net, "#c", "remember hello world");
        engine.runUserCommand(&net, "#c", "remember second line");
        engine.runUserCommand(&net, "#c", "recall");
        QCOMPARE(echoes, QStringList{"lines 2 first hello world"});
        // The file really lives inside the sandbox.
        QVERIFY(QFile::exists(sandbox.filePath("notes.txt")));
    }

    void fileIoCannotEscapeSandbox()
    {
        QTemporaryDir sandbox;
        QTemporaryDir outside;
        const QString victim = outside.filePath("victim.txt");

        Network net(config());
        ScriptEngine engine(sandbox.path());
        engine.attachNetwork(&net);

        // Both a relative traversal and an absolute path must be contained.
        engine.runUserCommand(&net, "#c", "write ../../victim.txt pwned");
        engine.runUserCommand(&net, "#c", QStringLiteral("write %1 pwned").arg(victim));

        QVERIFY(!QFile::exists(victim)); // never written outside the sandbox
        // The traversal name collapses to a safe basename inside the sandbox.
        QVERIFY(QFile::exists(sandbox.filePath("victim.txt")));
    }

    void iniReadWrite()
    {
        QTemporaryDir sandbox;
        Network net(config());
        ScriptEngine engine(sandbox.path());
        QStringList echoes;
        engine.setEchoSink([&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.attachNetwork(&net);
        engine.loadSource(
            "alias save { writeini cfg.ini Settings theme $1 }\n"
            "alias load { echo theme is $readini(cfg.ini,Settings,theme) }");
        engine.runUserCommand(&net, "#c", "save dark");
        engine.runUserCommand(&net, "#c", "load");
        QCOMPARE(echoes, QStringList{"theme is dark"});
    }

    void actionEventFires()
    {
        Network net(config());
        ScriptEngine engine;
        QStringList echoes;
        engine.setEchoSink(
            [&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.loadSource("on *:ACTION:*slaps*:#:{ echo violence from $nick }");
        engine.attachNetwork(&net);

        net.handleMessage(IrcMessage::parse(
            ":bob!b@h PRIVMSG #room :\x01" "ACTION slaps someone\x01"));
        QCOMPARE(echoes, QStringList{"violence from bob"});
    }

    void socketsRefusedByDefault()
    {
        Network net(config());
        ScriptEngine engine;
        QStringList echoes;
        engine.setEchoSink([&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.attachNetwork(&net);
        QVERIFY(!engine.socketsAllowed());

        engine.runUserCommand(&net, "#c", "sockopen s 127.0.0.1 9");
        QVERIFY(!engine.sockExists("s"));                 // never opened
        QVERIFY(echoes.last().contains("refused"));       // told the user why
    }

    void socketRoundTripWhenAllowed()
    {
        // A tiny echo-ish server: on connect, greet; reply to a request line.
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&server] {
            QTcpSocket *c = server.nextPendingConnection();
            QObject::connect(c, &QTcpSocket::readyRead, c, [c] {
                const QByteArray in = c->readAll();
                if (in.contains("PING"))
                    c->write("PONG one\r\nPONG two\r\n");
            });
            c->write("HELLO\r\n");
        });

        Network net(config());
        ScriptEngine engine;
        engine.setSocketsAllowed(true);
        QStringList echoes;
        engine.setEchoSink([&](Network *, const QString &, const QString &t) { echoes += t; });
        engine.attachNetwork(&net);
        engine.loadSource(
            "on *:SOCKOPEN:req:{ sockwrite -n req PING }\n"
            "on *:SOCKREAD:req:{ sockread %line | echo got %line }");

        engine.runUserCommand(
            &net, "",
            QStringLiteral("sockopen req 127.0.0.1 %1").arg(server.serverPort()));

        QVERIFY(QTest::qWaitFor([&] { return echoes.size() >= 3; }, 5000));
        QCOMPARE(echoes.at(0), QString("got HELLO"));
        QCOMPARE(echoes.at(1), QString("got PONG one")); // multi-line delivery
        QCOMPARE(echoes.at(2), QString("got PONG two"));
        QVERIFY(engine.sockExists("req"));
    }

    void oversizedSocketDataClosesConnection()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [&server] {
            QTcpSocket *c = server.nextPendingConnection();
            // Blast >1 MiB with no newline so the read buffer cap trips.
            c->write(QByteArray(1200000, 'x'));
        });

        Network net(config());
        ScriptEngine engine;
        engine.setSocketsAllowed(true);
        engine.attachNetwork(&net);
        engine.runUserCommand(
            &net, "", QStringLiteral("sockopen big 127.0.0.1 %1").arg(server.serverPort()));

        QVERIFY(QTest::qWaitFor([&] { return !engine.sockExists("big"); }, 5000));
    }
};

QTEST_GUILESS_MAIN(TestScriptEngine)
#include "tst_scriptengine.moc"
