#include "modes.h"

#include <QTest>

using namespace ircade;

class TestModes : public QObject
{
    Q_OBJECT

private slots:
    void mixedChanges()
    {
        Isupport is; // defaults: PREFIX=(ov)@+, CHANMODES=beI,k,l,imnpst
        const auto changes = parseModeChanges(is, {"+ov-b", "alice", "bob", "*!*@bad.host"});
        QCOMPARE(changes.size(), 3);

        QCOMPARE(changes[0].mode, QChar(u'o'));
        QVERIFY(changes[0].set);
        QVERIFY(changes[0].isPrefix);
        QCOMPARE(changes[0].arg, "alice");

        QCOMPARE(changes[1].mode, QChar(u'v'));
        QCOMPARE(changes[1].arg, "bob");

        QCOMPARE(changes[2].mode, QChar(u'b'));
        QVERIFY(!changes[2].set);
        QVERIFY(!changes[2].isPrefix);
        QCOMPARE(changes[2].arg, "*!*@bad.host");
    }

    void setParamOnlyWhenSet()
    {
        Isupport is;
        const auto set = parseModeChanges(is, {"+l", "50"});
        QCOMPARE(set[0].arg, "50");
        const auto unset = parseModeChanges(is, {"-l"});
        QVERIFY(unset[0].arg.isEmpty());
    }

    void keyAlwaysParam()
    {
        Isupport is;
        const auto changes = parseModeChanges(is, {"-k+i", "secret"});
        QCOMPARE(changes[0].arg, "secret");
        QVERIFY(changes[1].arg.isEmpty());
    }

    void missingArgsAreSafe()
    {
        Isupport is;
        const auto changes = parseModeChanges(is, {"+ooo", "alice"});
        QCOMPARE(changes.size(), 3);
        QCOMPARE(changes[0].arg, "alice");
        QVERIFY(changes[1].arg.isEmpty());
        QVERIFY(changes[2].arg.isEmpty());
        QVERIFY(parseModeChanges(is, {}).isEmpty());
        QVERIFY(parseModeChanges(is, {"+-+-"}).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestModes)
#include "tst_modes.moc"
