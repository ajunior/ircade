#include "network.h"
#include "userlistmodel.h"

#include <QSignalSpy>
#include <QTest>

using namespace ircade;

// State-tracking tests: protocol messages are injected straight into
// Network::handleMessage — no socket involved.
class TestNetwork : public QObject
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

    static void inject(Network &n, const QByteArray &line)
    {
        n.handleMessage(IrcMessage::parse(line));
    }

private slots:
    void isupportAndNames()
    {
        Network n(config());
        inject(n, ":srv 005 me PREFIX=(qaohv)~&@%+ CHANMODES=beI,k,l,imnpst CASEMAPPING=rfc1459 "
                  ":are supported by this server");
        QCOMPARE(n.isupport().prefixModes(), QString("qaohv"));

        inject(n, ":me!u@h JOIN #Test");
        Buffer *chan = n.findBuffer("#test"); // case-folded lookup
        QVERIFY(chan);
        QCOMPARE(chan->bufferType(), Buffer::Type::Channel);

        inject(n, ":srv 353 me = #Test :@alice +bob carol!c@host.tld ~dan");
        inject(n, ":srv 366 me #Test :End of /NAMES list.");
        QCOMPARE(chan->users()->count(), 4);
        // sorted by rank: ~dan, @alice, +bob, carol
        QCOMPARE(chan->users()->nicks(), (QStringList{"dan", "alice", "bob", "carol"}));
        QCOMPARE(chan->users()->highestPrefix("alice"), QString("@"));
        QCOMPARE(chan->users()->userInfo("carol").host, QString("host.tld")); // userhost-in-names
    }

    void joinPartQuitKick()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        inject(n, ":alice!a@h JOIN #c");
        inject(n, ":bob!b@h JOIN #c");
        QCOMPARE(chan->users()->count(), 3);

        inject(n, ":alice!a@h PART #c :bye");
        QVERIFY(!chan->users()->contains("alice"));

        inject(n, ":bob!b@h QUIT :Ping timeout");
        QVERIFY(!chan->users()->contains("bob"));

        inject(n, ":alice!a@h JOIN #c");
        inject(n, ":alice!a@h KICK #c me :out");
        QCOMPARE(chan->users()->count(), 0); // we were kicked: list cleared
    }

    void modeChangesUpdatePrefixes()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        inject(n, ":alice!a@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QCOMPARE(chan->users()->highestPrefix("alice"), QString());

        inject(n, ":op!o@h MODE #c +ov alice alice");
        QCOMPARE(chan->users()->highestPrefix("alice"), QString("@"));
        QCOMPARE(chan->users()->userInfo("alice").modes, QString("ov"));

        inject(n, ":op!o@h MODE #c -o alice");
        QCOMPARE(chan->users()->highestPrefix("alice"), QString("+"));
    }

    void nickChangeFollowsQueriesAndChannels()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        inject(n, ":alice!a@h JOIN #c");
        inject(n, ":alice!a@h PRIVMSG me :hi there"); // opens a query
        Buffer *query = n.findBuffer("alice");
        QVERIFY(query);
        QCOMPARE(query->bufferType(), Buffer::Type::Query);

        inject(n, ":alice!a@h NICK :eve");
        QVERIFY(n.findBuffer("#c")->users()->contains("eve"));
        QVERIFY(!n.findBuffer("#c")->users()->contains("alice"));
        QCOMPARE(n.findBuffer("eve"), query);
        QCOMPARE(query->name(), QString("eve"));
    }

    void privmsgRouting()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QSignalSpy chanSpy(chan, &Buffer::lineAppended);

        inject(n, ":alice!a@h PRIVMSG #c :hello channel");
        QCOMPARE(chanSpy.count(), 1);
        const auto line = chanSpy.last().at(0).value<Buffer::Line>();
        QCOMPARE(line.kind, QString("message"));
        QCOMPARE(line.nick, QString("alice"));
        QCOMPARE(line.text, QString("hello channel"));

        inject(n, ":srv.example NOTICE me :server notice");
        // no query buffer for a server notice
        QVERIFY(!n.findBuffer("srv.example"));
    }

    void ctcpActionAndTopic()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QSignalSpy spy(chan, &Buffer::lineAppended);

        inject(n, ":alice!a@h PRIVMSG #c :\x01" "ACTION waves\x01");
        auto line = spy.last().at(0).value<Buffer::Line>();
        QCOMPARE(line.kind, QString("action"));
        QCOMPARE(line.text, QString("waves"));

        inject(n, ":alice!a@h TOPIC #c :new topic");
        QCOMPARE(chan->topic(), QString("new topic"));
    }

    void serverTimeTagUsed()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QSignalSpy spy(chan, &Buffer::lineAppended);
        inject(n, "@time=2026-01-02T03:04:05.000Z :alice!a@h PRIVMSG #c :hi");
        const auto line = spy.last().at(0).value<Buffer::Line>();
        const QString expected = QDateTime::fromString(QStringLiteral("2026-01-02T03:04:05.000Z"),
                                                       Qt::ISODateWithMs)
                                     .toLocalTime()
                                     .toString(QStringLiteral("hh:mm"));
        QCOMPARE(line.time, expected);
    }

    void ignoredUsersAreSilent()
    {
        Network n(config());
        n.addIgnore("troll");
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QSignalSpy spy(chan, &Buffer::lineAppended);

        inject(n, ":troll!t@h PRIVMSG #c :abuse");
        inject(n, ":troll!t@h NOTICE #c :more abuse");
        QCOMPARE(spy.count(), 0);

        inject(n, ":friend!f@h PRIVMSG #c :hello");
        QCOMPARE(spy.count(), 1);
    }

    void monitorNumericsEmitNotify()
    {
        Network n(config());
        QSignalSpy spy(&n, &Network::notifyChanged);
        inject(n, ":srv 730 me :friend!u@h,other!x@y");
        inject(n, ":srv 731 me :friend");
        QCOMPARE(spy.count(), 3);
        QCOMPARE(spy.at(0).at(0).toString(), QString("friend"));
        QCOMPARE(spy.at(0).at(1).toBool(), true);
        QCOMPARE(spy.at(2).at(1).toBool(), false);
    }

    void channelListAccumulates()
    {
        Network n(config());
        QSignalSpy spy(&n, &Network::channelListReady);
        inject(n, ":srv 321 me Channel :Users Name");
        inject(n, ":srv 322 me #big 4321 :The big channel");
        inject(n, ":srv 322 me #small 2 :");
        inject(n, ":srv 323 me :End of /LIST");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toInt(), 2);
        const QVariantMap first = n.channelList().first().toMap();
        QCOMPARE(first.value("name").toString(), QString("#big"));
        QCOMPARE(first.value("users").toInt(), 4321);
    }

    void whoisIsFormatted()
    {
        Network n(config());
        QSignalSpy spy(n.serverBuffer(), &Buffer::lineAppended);
        inject(n, ":srv 311 me alice ali host.tld * :Alice A.");
        inject(n, ":srv 319 me alice :@#chan1 +#chan2");
        inject(n, ":srv 318 me alice :End of /WHOIS list.");
        QCOMPARE(spy.count(), 3);
        QCOMPARE(spy.at(0).at(0).value<Buffer::Line>().text,
                 QString("alice is ali@host.tld (Alice A.)"));
        QCOMPARE(spy.at(1).at(0).value<Buffer::Line>().text,
                 QString("alice is on: @#chan1 +#chan2"));
    }

    void highlightWordsTrigger()
    {
        Network n(config());
        n.setHighlightWords({"qt6"});
        inject(n, ":me!u@h JOIN #c");
        QSignalSpy spy(&n, &Network::highlightReceived);
        inject(n, ":alice!a@h PRIVMSG #c :anyone using QT6 here?");
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(1).toString(), QString("alice"));
        inject(n, ":alice!a@h PRIVMSG #c :nothing relevant");
        QCOMPARE(spy.count(), 1);
    }

    void displayTextIsSanitized()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        QSignalSpy spy(chan, &Buffer::lineAppended);

        // A message carrying an ESC-based terminal sequence and a bold code.
        inject(n, ":alice!a@h PRIVMSG #c :hi\x1B[31m\x02there\x02");
        const auto line = spy.last().at(0).value<Buffer::Line>();
        QVERIFY(!line.text.contains(QChar(0x1B)));            // ESC stripped
        QVERIFY(line.text.contains(QChar(0x02)));             // bold code preserved
        QVERIFY(line.text.contains(QLatin1String("there")));

        // Topics are sanitized too.
        inject(n, ":alice!a@h TOPIC #c :welcome\x07 all");
        QVERIFY(!chan->topic().contains(QChar(0x07)));        // BEL stripped
        QVERIFY(chan->topic().contains(QLatin1String("welcome")));
    }

    void awayNotify()
    {
        Network n(config());
        inject(n, ":me!u@h JOIN #c");
        inject(n, ":alice!a@h JOIN #c");
        Buffer *chan = n.findBuffer("#c");
        inject(n, ":alice!a@h AWAY :brb");
        QVERIFY(chan->users()->userInfo("alice").away);
        inject(n, ":alice!a@h AWAY");
        QVERIFY(!chan->users()->userInfo("alice").away);
    }
};

QTEST_GUILESS_MAIN(TestNetwork)
#include "tst_network.moc"
