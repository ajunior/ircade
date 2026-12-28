#include "ircmessage.h"

#include <QTest>

using namespace ircade;

class TestIrcMessage : public QObject
{
    Q_OBJECT

private slots:
    void parseSimple()
    {
        const IrcMessage m = IrcMessage::parse("PING :irc.example.com\r\n");
        QVERIFY(m.isValid());
        QCOMPARE(m.command, "PING");
        QCOMPARE(m.params, QStringList{"irc.example.com"});
        QVERIFY(m.tags.isEmpty());
        QVERIFY(m.prefix.isEmpty());
    }

    void parseFull()
    {
        const IrcMessage m = IrcMessage::parse(
            "@time=2026-01-01T00:00:00.000Z;+draft/reply=abc :dan!d@host.tld PRIVMSG #chan :Hey!");
        QCOMPARE(m.tag("time"), "2026-01-01T00:00:00.000Z");
        QCOMPARE(m.tag("+draft/reply"), "abc");
        QCOMPARE(m.prefix, "dan!d@host.tld");
        QCOMPARE(m.nick(), "dan");
        QCOMPARE(m.user(), "d");
        QCOMPARE(m.host(), "host.tld");
        QCOMPARE(m.command, "PRIVMSG");
        QCOMPARE(m.params, (QStringList{"#chan", "Hey!"}));
    }

    void parseNoTrailing()
    {
        const IrcMessage m = IrcMessage::parse("MODE #chan +o nick");
        QCOMPARE(m.params, (QStringList{"#chan", "+o", "nick"}));
    }

    void parseEmptyTrailing()
    {
        const IrcMessage m = IrcMessage::parse("PRIVMSG #chan :");
        QCOMPARE(m.params, (QStringList{"#chan", ""}));
    }

    void parseColonInTrailing()
    {
        const IrcMessage m = IrcMessage::parse("PRIVMSG #chan :a :b :c");
        QCOMPARE(m.trailing(), "a :b :c");
    }

    void parseExtraSpaces()
    {
        const IrcMessage m = IrcMessage::parse(":srv  001  me  :Welcome");
        QCOMPARE(m.command, "001");
        QCOMPARE(m.params, (QStringList{"me", "Welcome"}));
        QVERIFY(m.isNumeric());
    }

    void parseCommandLowercased()
    {
        QCOMPARE(IrcMessage::parse("privmsg #c :x").command, "PRIVMSG");
    }

    void tagEscaping()
    {
        const IrcMessage m = IrcMessage::parse("@key=a\\sb\\:c\\\\d\\r\\n;empty PING");
        QCOMPARE(m.tag("key"), QString("a b;c\\d\r\n"));
        QVERIFY(m.tags.contains("empty"));
        QCOMPARE(m.tag("empty"), QString());
        // round trip
        const QString original = QStringLiteral("a b;c\\d\r\n");
        QCOMPARE(IrcMessage::unescapeTagValue(IrcMessage::escapeTagValue(original)), original);
    }

    void malformedNeverCrashes()
    {
        const QList<QByteArray> inputs = {
            "", "\r\n", ":", ":prefix", "@", "@tags", "@tags ", ": ", "::", "@;;;= PING",
            QByteArray("\x00\x01\x02garbage\xff\xfe", 12), ":only-prefix ", "@a=b :p ",
        };
        for (const QByteArray &input : inputs) {
            const IrcMessage m = IrcMessage::parse(input); // must not crash
            Q_UNUSED(m);
        }
    }

    void invalidUtf8Replaced()
    {
        const IrcMessage m = IrcMessage::parse("PRIVMSG #c :a\xc3\x28z");
        QVERIFY(m.trailing().contains(QChar(0xFFFD)));
    }

    void serializeBasic()
    {
        IrcMessage m;
        m.command = "PRIVMSG";
        m.params = {"#chan", "hello world"};
        QCOMPARE(m.serialized(), QByteArray("PRIVMSG #chan :hello world\r\n"));
    }

    void serializeStripsInjection()
    {
        IrcMessage m;
        m.command = "PRIVMSG";
        m.params = {"#chan", "hi\r\nQUIT :owned"};
        const QByteArray wire = m.serialized();
        QCOMPARE(wire.count("\r\n"), 1);
        QVERIFY(wire.endsWith("\r\n"));
        QVERIFY(!wire.contains("\nQUIT"));
        // middle params can't smuggle spaces into new params
        IrcMessage m2;
        m2.command = "JOIN";
        m2.params = {"#a #b", "key"};
        QCOMPARE(m2.serialized(), QByteArray("JOIN #a#b key\r\n"));
    }

    void serializeLengthCapped()
    {
        IrcMessage m;
        m.command = "PRIVMSG";
        m.params = {"#chan", QString(1000, u'x')};
        QVERIFY(m.serialized().size() <= IrcMessage::MaxBodyBytes);
        // multibyte: never split a codepoint
        IrcMessage m2;
        m2.command = "PRIVMSG";
        m2.params = {"#chan", QString(300, QChar(0x00E9))}; // é = 2 bytes each
        const QByteArray wire = m2.serialized();
        QVERIFY(wire.size() <= IrcMessage::MaxBodyBytes);
        QVERIFY(!QString::fromUtf8(wire).contains(QChar(0xFFFD)));
    }

    void serializeTags()
    {
        IrcMessage m;
        m.command = "TAGMSG";
        m.params = {"#chan"};
        m.tags.insert("+draft/react", "smile y");
        QCOMPARE(m.serialized(), QByteArray("@+draft/react=smile\\sy TAGMSG #chan\r\n"));
    }

    void truncateUtf8Boundary()
    {
        const QByteArray e = QStringLiteral("é").toUtf8(); // 2 bytes
        QByteArray s = e.repeated(5);                      // 10 bytes
        QCOMPARE(IrcMessage::truncateUtf8(s, 5).size(), 4);
        QCOMPARE(IrcMessage::truncateUtf8(s, 4).size(), 4);
        QCOMPARE(IrcMessage::truncateUtf8(s, 20).size(), 10);
    }
};

QTEST_GUILESS_MAIN(TestIrcMessage)
#include "tst_ircmessage.moc"
