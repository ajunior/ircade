#include "isupport.h"

#include <QTest>

using namespace ircade;

class TestIsupport : public QObject
{
    Q_OBJECT

private slots:
    void defaults()
    {
        const Isupport is;
        QVERIFY(is.isChannel(u"#chan"));
        QVERIFY(is.isChannel(u"&local"));
        QVERIFY(!is.isChannel(u"nick"));
        QCOMPARE(is.prefixForMode(u'o'), QChar(u'@'));
        QCOMPARE(is.modeForPrefix(u'+'), QChar(u'v'));
        QCOMPARE(is.caseMapping(), CaseMapping::Rfc1459);
    }

    void applyAndDerive()
    {
        Isupport is;
        is.applyTokens({"PREFIX=(qaohv)~&@%+", "CHANMODES=beI,k,l,imnpst", "CASEMAPPING=ascii",
                        "CHANTYPES=#", "NETWORK=Libera.Chat", "MODES=4"});
        QCOMPARE(is.prefixModes(), QString("qaohv"));
        QCOMPARE(is.prefixChars(), QString("~&@%+"));
        QCOMPARE(is.prefixForMode(u'a'), QChar(u'&'));
        QCOMPARE(is.prefixRank(u'~'), 0);
        QCOMPARE(is.prefixRank(u'+'), 4);
        QCOMPARE(is.prefixRank(u'x'), -1);
        QCOMPARE(is.caseMapping(), CaseMapping::Ascii);
        QVERIFY(!is.isChannel(u"&local")); // CHANTYPES=# only
        QCOMPARE(is.network(), QString("Libera.Chat"));
        QCOMPARE(is.intValue("MODES", 3), 4);
        QCOMPARE(is.chanModes().listModes, QString("beI"));
        QCOMPARE(is.chanModes().setParamModes, QString("l"));
    }

    void removalRestoresDefaults()
    {
        Isupport is;
        is.applyTokens({"CASEMAPPING=ascii", "PREFIX=(q)~"});
        is.applyTokens({"-CASEMAPPING", "-PREFIX"});
        QCOMPARE(is.caseMapping(), CaseMapping::Rfc1459);
        QCOMPARE(is.prefixChars(), QString("@+"));
    }

    void valueEscapes()
    {
        Isupport is;
        is.applyTokens({"KEY=a\\x20b"});
        QCOMPARE(is.value("KEY"), QString("a b"));
    }

    void malformedPrefixIgnored()
    {
        Isupport is;
        is.applyTokens({"PREFIX=(ov)@"}); // length mismatch -> no prefixes
        QCOMPARE(is.prefixChars(), QString());
        QVERIFY(!is.isPrefixChar(u'@'));
    }

    void folding()
    {
        Isupport is;
        QVERIFY(is.same(u"Foo[]", u"foo{}"));
        is.applyTokens({"CASEMAPPING=ascii"});
        QVERIFY(!is.same(u"Foo[]", u"foo{}"));
        QVERIFY(is.same(u"Foo", u"foo"));
    }
};

QTEST_GUILESS_MAIN(TestIsupport)
#include "tst_isupport.moc"
