#include "dcc.h"

#include <QTest>

using namespace ircade;

class TestDcc : public QObject
{
    Q_OBJECT

private slots:
    void parseChat()
    {
        const auto o = dcc::parse(u"CHAT chat 3232235777 5000");
        QVERIFY(o.has_value());
        QCOMPARE(o->type, dcc::Type::Chat);
        QCOMPARE(o->address, QHostAddress("192.168.1.1"));
        QCOMPARE(o->port, quint16(5000));
        QVERIFY(!o->passive);
    }

    void parseSend()
    {
        const auto o = dcc::parse(u"SEND cat.jpg 3232235777 5001 20480");
        QVERIFY(o.has_value());
        QCOMPARE(o->type, dcc::Type::Send);
        QCOMPARE(o->argument, QString("cat.jpg"));
        QCOMPARE(o->address, QHostAddress("192.168.1.1"));
        QCOMPARE(o->port, quint16(5001));
        QCOMPARE(o->fileSize, quint64(20480));
    }

    void parseSendQuotedFilename()
    {
        const auto o = dcc::parse(u"SEND \"my holiday.jpg\" 16909060 5002 100");
        QVERIFY(o.has_value());
        QCOMPARE(o->argument, QString("my holiday.jpg"));
        QCOMPARE(o->address, QHostAddress("1.2.3.4"));
        QCOMPARE(o->fileSize, quint64(100));
    }

    void parseIPv6()
    {
        const auto o = dcc::parse(u"CHAT chat ::1 6000");
        QVERIFY(o.has_value());
        QCOMPARE(o->address, QHostAddress("::1"));
    }

    void parsePassiveSend()
    {
        const auto o = dcc::parse(u"SEND file.bin 0 0 4096 1234");
        QVERIFY(o.has_value());
        QVERIFY(o->passive);
        QCOMPARE(o->port, quint16(0));
        QCOMPARE(o->token, quint32(1234));
    }

    void parseResume()
    {
        const auto o = dcc::parse(u"RESUME file.bin 5001 1024");
        QVERIFY(o.has_value());
        QCOMPARE(o->type, dcc::Type::Resume);
        QCOMPARE(o->position, quint64(1024));
    }

    void parseRejectsMalformed()
    {
        QVERIFY(!dcc::parse(u"").has_value());
        QVERIFY(!dcc::parse(u"SEND").has_value());
        QVERIFY(!dcc::parse(u"SEND file 999").has_value());
        QVERIFY(!dcc::parse(u"CHAT chat notanip 5000").has_value());
        QVERIFY(!dcc::parse(u"SEND f 3232235777 99999 10").has_value()); // port > 65535
        QVERIFY(!dcc::parse(u"BOGUS x y z").has_value());
        QVERIFY(!dcc::parse(u"CHAT chat 4294967296 5000").has_value()); // IP > 32 bits
    }

    void addressRoundTrip()
    {
        QCOMPARE(dcc::encodeAddress(QHostAddress("192.168.1.1")), QString("3232235777"));
        QCOMPARE(dcc::decodeAddress(u"3232235777"), QHostAddress("192.168.1.1"));
        QCOMPARE(dcc::encodeAddress(QHostAddress("::1")), QString("::1"));
    }

    // ── The security-critical part (security.md §3) ──────────────────────────

    void sanitizeStripsPathTraversal()
    {
        QCOMPARE(dcc::sanitizeFileName(u"../../etc/passwd"), QString("passwd"));
        QCOMPARE(dcc::sanitizeFileName(u"/etc/shadow"), QString("shadow"));
        QCOMPARE(dcc::sanitizeFileName(u"..\\..\\Windows\\system32\\evil.dll"),
                 QString("evil.dll"));
        QCOMPARE(dcc::sanitizeFileName(u"C:\\Users\\bob\\.bashrc"), QString("bashrc"));
    }

    void sanitizeNeverEscapesDir()
    {
        for (const QString &name : {QStringLiteral(".."), QStringLiteral("."),
                                    QStringLiteral("../.."), QStringLiteral("/"),
                                    QStringLiteral("\\"), QStringLiteral("...")}) {
            const QString safe = dcc::sanitizeFileName(name);
            QVERIFY(!safe.contains(u'/'));
            QVERIFY(!safe.contains(u'\\'));
            QVERIFY(safe != QLatin1String("."));
            QVERIFY(safe != QLatin1String(".."));
            QVERIFY(!safe.isEmpty());
        }
    }

    void sanitizeStripsControlAndLeadingDots()
    {
        QString withControls = QStringLiteral("ab");
        withControls += QChar(0x01);
        withControls += QChar(0x02);
        withControls += QStringLiteral("cd");
        QCOMPARE(dcc::sanitizeFileName(withControls), QString("abcd"));
        QCOMPARE(dcc::sanitizeFileName(u".hidden"), QString("hidden"));

        QString withNul = QStringLiteral("na");
        withNul += QChar(0x00);
        withNul += QStringLiteral("me");
        QCOMPARE(dcc::sanitizeFileName(withNul), QString("name"));
    }

    void sanitizeReservedNames()
    {
        QVERIFY(dcc::sanitizeFileName(u"CON").startsWith(u'_'));
        QVERIFY(dcc::sanitizeFileName(u"lpt1.txt").startsWith(u'_'));
        QCOMPARE(dcc::sanitizeFileName(u"contract.pdf"), QString("contract.pdf")); // not reserved
    }

    void quoting()
    {
        QCOMPARE(dcc::quoteFileName("plain.txt"), QString("plain.txt"));
        QCOMPARE(dcc::quoteFileName("has space.txt"), QString("\"has space.txt\""));
    }
};

QTEST_GUILESS_MAIN(TestDcc)
#include "tst_dcc.moc"
