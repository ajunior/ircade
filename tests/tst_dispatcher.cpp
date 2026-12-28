#include "appcontroller.h"
#include "userlistmodel.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace ircade;

// Command-dispatcher tests: drive AppController::submitInput and observe what
// the Network hands to the (never-opened) connection via _sendRequested.
class TestDispatcher : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    std::unique_ptr<AppController> makeController()
    {
        auto ctl = std::make_unique<AppController>(
            m_dir.filePath(QStringLiteral("networks.json")), nullptr);
        // Attach a network without connecting.
        Network::Config cfg;
        cfg.name = "test";
        cfg.connection.host = "irc.example.test";
        cfg.connection.nick = "me";
        cfg.connection.autoReconnect = false;
        ctl->client()->addNetwork(cfg);
        return ctl;
    }

    static QStringList sentCommands(QSignalSpy &spy)
    {
        QStringList out;
        for (int i = 0; i < spy.count(); ++i)
            out += spy.at(i).at(0).value<IrcMessage>().serialized().chopped(2);
        return out;
    }

private slots:
    void joinAndRawCommands()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();
        QSignalSpy spy(net, &Network::_sendRequested);
        QSignalSpy rawSpy(net, &Network::_sendRawRequested);

        ctl->submitInput("/join #ircade key1");
        ctl->submitInput("/nick newnick");
        ctl->submitInput("/raw PRIVMSG x :y");
        ctl->submitInput("/unknowncmd arg1 arg2");

        const QStringList sent = sentCommands(spy);
        QCOMPARE(sent.at(0), "JOIN #ircade key1");
        QCOMPARE(sent.at(1), "NICK newnick");
        // raw lines and unknown commands pass through verbatim (mIRC behaviour)
        QCOMPARE(rawSpy.at(0).at(0).toByteArray(), "PRIVMSG x :y");
        QCOMPARE(rawSpy.at(1).at(0).toByteArray(), "UNKNOWNCMD arg1 arg2");
    }

    void messageToServerBufferIsRejected()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();
        QSignalSpy spy(net, &Network::_sendRequested);
        QSignalSpy lineSpy(net->serverBuffer(), &Buffer::lineAppended);

        ctl->submitInput("hello world"); // current buffer is the server console
        QCOMPARE(spy.count(), 0);
        QCOMPARE(lineSpy.count(), 1); // feedback line
        QCOMPARE(lineSpy.at(0).at(0).value<Buffer::Line>().kind, QString("error"));
    }

    void queryOpensBufferAndEscapedSlash()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();
        QSignalSpy spy(net, &Network::_sendRequested);

        ctl->submitInput("/query alice hi there");
        QVERIFY(net->findBuffer("alice"));
        QCOMPARE(ctl->currentBuffer()->name(), QString("alice"));
        QCOMPARE(sentCommands(spy).last(), "PRIVMSG alice :hi there");

        // "//text" sends a literal "/text" message to the now-current query.
        ctl->submitInput("//slap");
        QCOMPARE(sentCommands(spy).last(), "PRIVMSG alice :/slap");
    }

    void meNeedsChatWindowAndWorksInQuery()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();
        QSignalSpy spy(net, &Network::_sendRequested);

        ctl->submitInput("/me waves"); // server console: rejected
        QCOMPARE(spy.count(), 0);

        ctl->submitInput("/query bob");
        ctl->submitInput("/me waves");
        QCOMPARE(sentCommands(spy).last(),
                 QString("PRIVMSG bob :\x01") + "ACTION waves\x01");
    }

    void unreadAndHighlightTracking()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();

        net->handleMessage(IrcMessage::parse(":me!u@h JOIN #c"));
        Buffer *chan = net->findBuffer("#c");
        const int chanRow = ctl->buffers()->rowOf(chan);
        QVERIFY(chanRow >= 0);

        // Not the current buffer: a channel message counts as unread…
        ctl->selectBuffer(0);
        net->handleMessage(IrcMessage::parse(":alice!a@h PRIVMSG #c :hi all"));
        QCOMPARE(chan->unreadCount(), 1);
        QVERIFY(!chan->hasHighlight());

        // …and a mention of our nick sets the highlight flag.
        net->handleMessage(IrcMessage::parse(":alice!a@h PRIVMSG #c :me: ping!"));
        QVERIFY(chan->hasHighlight());

        // Selecting the buffer clears both.
        ctl->selectBuffer(chanRow);
        QCOMPARE(chan->unreadCount(), 0);
        QVERIFY(!chan->hasHighlight());

        // Lines in the current buffer never count as unread.
        net->handleMessage(IrcMessage::parse(":alice!a@h PRIVMSG #c :more"));
        QCOMPARE(chan->unreadCount(), 0);
    }

    void savedNetworksPersistWithTightPermissions()
    {
        const QString path = m_dir.filePath(QStringLiteral("persist.json"));
        {
            AppController ctl(path, nullptr);
            ctl.saveNetwork({{"name", "libera"},
                             {"host", "irc.libera.chat"},
                             {"nick", "me"},
                             {"saslPassword", "secret"}});
        }
        {
            AppController ctl(path, nullptr);
            QCOMPARE(ctl.savedNetworks().size(), 1);
            QCOMPARE(ctl.savedNetworks().first().toMap().value("host").toString(),
                     QString("irc.libera.chat"));
        }
        const QFileDevice::Permissions perms = QFile(path).permissions();
        QVERIFY(!(perms & QFileDevice::ReadGroup));
        QVERIFY(!(perms & QFileDevice::ReadOther));
    }

    void completions()
    {
        auto ctl = makeController();
        Network *net = ctl->client()->networks().first();
        net->handleMessage(IrcMessage::parse(":me!u@h JOIN #chan"));
        net->handleMessage(IrcMessage::parse(":srv 353 me = #chan :@alice bob Barry"));
        net->handleMessage(IrcMessage::parse(":srv 366 me #chan :End"));
        ctl->selectBuffer(ctl->buffers()->rowOf(net->findBuffer("#chan")));

        QCOMPARE(ctl->completionsFor("/j"), QStringList{"/join"});
        QCOMPARE(ctl->completionsFor("b"), (QStringList{"Barry", "bob"}));
        QCOMPARE(ctl->completionsFor("#ch"), QStringList{"#chan"});
        QVERIFY(ctl->completionsFor("zzz").isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestDispatcher)
#include "tst_dispatcher.moc"
