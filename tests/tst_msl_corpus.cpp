#include "network.h"
#include "scriptengine.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ircade;

// mIRC-script compatibility corpus: each case loads a real-world-style .mrc
// script from tests/corpus/ and drives it through the full ScriptEngine +
// Network stack (a real, socket-less network and a real file sandbox), exactly
// as the running app would. The point is to surface engine gaps against scripts
// written the way people actually write them.
class TestMslCorpus : public QObject
{
    Q_OBJECT

    // Per-case harness bundling engine, network, sandbox and output capture.
    struct Harness
    {
        QTemporaryDir sandbox;
        ScriptEngine engine;
        Network *net;
        QStringList echoes;
        QStringList sent; // "target\ttext" for each PRIVMSG the script sent

        explicit Harness(const QString &scriptFile)
            : engine(sandbox.path()), net(makeNetwork())
        {
            engine.setEchoSink(
                [this](Network *, const QString &, const QString &t) { echoes += t; });
            QObject::connect(net, &Network::_sendRequested, net,
                             [this](const IrcMessage &m) {
                                 if (m.command == QLatin1String("PRIVMSG"))
                                     sent += m.param(0) + "\t" + m.param(1);
                             });
            engine.attachNetwork(net);

            QFile f(QStringLiteral(CORPUS_DIR "/") + scriptFile);
            const bool opened = f.open(QIODevice::ReadOnly | QIODevice::Text);
            Q_ASSERT(opened);
            const QStringList notes = engine.loadSource(QString::fromUtf8(f.readAll()));
            Q_ASSERT_X(notes.isEmpty(), "corpus", qPrintable(scriptFile + ": " + notes.join(u';')));
        }
        ~Harness() { delete net; }

        static Network *makeNetwork()
        {
            Network::Config cfg;
            cfg.name = "test";
            cfg.connection.host = "irc.example.test";
            cfg.connection.nick = "mybot";
            cfg.connection.autoReconnect = false;
            return new Network(cfg);
        }

        void run(const QString &line) { engine.runUserCommand(net, "#room", line); }
        void text(const QString &chan, const QString &nick, const QString &msg)
        {
            net->handleMessage(IrcMessage::parse(
                QStringLiteral(":%1!u@h PRIVMSG %2 :%3").arg(nick, chan, msg).toUtf8()));
        }
        void join(const QString &chan, const QString &nick)
        {
            net->handleMessage(
                IrcMessage::parse(QStringLiteral(":%1!u@h JOIN %2").arg(nick, chan).toUtf8()));
        }
    };

private slots:
    void greeter()
    {
        Harness h("greeter.mrc");
        h.join("#room", "alice");
        QCOMPARE(h.sent, QStringList{"#room\tWelcome to #room, alice!"});

        h.sent.clear();
        h.join("#room", "mybot"); // our own join: no greeting
        QVERIFY(h.sent.isEmpty());

        // setgreet uses the ambient $chan (the active window) and $1- as the
        // text, so it is invoked from within the channel without a chan arg.
        h.run("setgreet be nice here");
        QCOMPARE(h.echoes.last(), QString("Greeting for #room saved"));
        h.run("showgreet #room");
        QCOMPARE(h.echoes.last(), QString("Greeting: be nice here"));
    }

    void floodProtection()
    {
        Harness h("flood.mrc");
        h.text("#room", "spammer", "one");
        h.text("#room", "spammer", "two");
        QVERIFY(h.sent.isEmpty());       // under threshold
        h.text("#room", "spammer", "three");
        QCOMPARE(h.sent, QStringList{"#room\tPlease slow down, spammer"});

        // A different nick has an independent counter.
        h.sent.clear();
        h.text("#room", "calm", "hello");
        QVERIFY(h.sent.isEmpty());
    }

    void trivia()
    {
        Harness h("trivia.mrc");
        h.run("setq paris");
        QCOMPARE(h.echoes.last(), QString("Answer set"));

        h.text("#room", "carol", "!answer london");
        QCOMPARE(h.sent.last(), QString("#room\tSorry carol, try again"));

        h.text("#room", "dave", "!answer paris");
        QCOMPARE(h.sent.last(), QString("#room\tCorrect, dave!"));
    }

    void stringtools()
    {
        Harness h("stringtools.mrc");
        h.run("wordcount the quick brown fox");
        QCOMPARE(h.echoes.last(), QString("4 words"));
        h.run("shout hello world");
        QCOMPARE(h.echoes.last(), QString("HELLO WORLD"));
        h.run("reverse abcde");
        QCOMPARE(h.echoes.last(), QString("edcba"));
        h.run("occurrences ab ababab");
        QCOMPARE(h.echoes.last(), QString("3 times"));
    }

    void seenTracker()
    {
        Harness h("seen.mrc");
        h.text("#room", "eve", "just passing through");
        h.run("seen eve");
        QCOMPARE(h.echoes.last(), QString("eve was last seen in #room"));
        h.run("seen nobody");
        QCOMPARE(h.echoes.last(), QString("I have not seen nobody"));
    }

    void calculator()
    {
        Harness h("calc.mrc");
        h.text("#room", "frank", "!calc 6 * 7");
        QCOMPARE(h.sent.last(), QString("#room\tfrank: 42"));
        h.run("c (2 + 3) * 4");
        QCOMPARE(h.echoes.last(), QString("= 20"));
    }

    void advancedFeatures()
    {
        Harness h("advanced.mrc");

        h.run("sum 10 20 30 40");
        QCOMPARE(h.echoes.last(), QString("sum is 100"));

        h.run("classify -5");
        QCOMPARE(h.echoes.last(), QString("negative"));
        h.run("classify 0");
        QCOMPARE(h.echoes.last(), QString("zero"));
        h.run("classify 7");
        QCOMPARE(h.echoes.last(), QString("positive"));

        h.run("firstwords 2 the quick brown fox");
        QCOMPARE(h.echoes.last(), QString("the quick."));

        h.run("commas one two three");
        QCOMPARE(h.echoes.last(), QString("one,two,three"));
    }
};

QTEST_GUILESS_MAIN(TestMslCorpus)
#include "tst_msl_corpus.moc"
