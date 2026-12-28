#include "ctcp.h"

#include <QTest>

using namespace ircade;

class TestCtcp : public QObject
{
    Q_OBJECT

private slots:
    void parseAction()
    {
        const auto m = ctcp::parse(QStringLiteral("\x01") + "ACTION waves at #chan" + QChar(0x01));
        QVERIFY(m.has_value());
        QCOMPARE(m->command, "ACTION");
        QCOMPARE(m->params, "waves at #chan");
    }

    void parseNoParamsAndNoClosingDelim()
    {
        const auto m = ctcp::parse(QStringLiteral("\x01") + QStringLiteral("VERSION"));
        QVERIFY(m.has_value());
        QCOMPARE(m->command, "VERSION");
        QVERIFY(m->params.isEmpty());
    }

    void notCtcp()
    {
        QVERIFY(!ctcp::parse(u"regular message").has_value());
        QVERIFY(!ctcp::parse(QStringView(u"\x01\x01")).has_value());
        QVERIFY(!ctcp::parse(u"").has_value());
    }

    void wrapRoundTrip()
    {
        const auto m = ctcp::parse(ctcp::wrap(QStringLiteral("PING"), QStringLiteral("12345")));
        QVERIFY(m.has_value());
        QCOMPARE(m->command, "PING");
        QCOMPARE(m->params, "12345");
    }

    void limiterBlocksFloods()
    {
        ctcp::ReplyLimiter limiter(3, 10000);
        QVERIFY(limiter.tryAcquire(0));
        QVERIFY(limiter.tryAcquire(1));
        QVERIFY(limiter.tryAcquire(2));
        QVERIFY(!limiter.tryAcquire(3));      // burst exhausted
        QVERIFY(!limiter.tryAcquire(9999));   // still same window
        QVERIFY(limiter.tryAcquire(10000));   // new window
    }
};

QTEST_GUILESS_MAIN(TestCtcp)
#include "tst_ctcp.moc"
