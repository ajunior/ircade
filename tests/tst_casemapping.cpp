#include "casemapping.h"

#include <QTest>

using namespace ircade;

class TestCaseMapping : public QObject
{
    Q_OBJECT

private slots:
    void rfc1459()
    {
        QCOMPARE(foldCase(u"Nick[a]\\~", CaseMapping::Rfc1459), QString("nick{a}|^"));
        QVERIFY(sameCaseFolded(u"FOO[]", u"foo{}", CaseMapping::Rfc1459));
        QVERIFY(sameCaseFolded(u"a~b", u"A^B", CaseMapping::Rfc1459));
    }

    void strictRfc1459()
    {
        QCOMPARE(foldCase(u"X[]\\~", CaseMapping::StrictRfc1459), QString("x{}|~"));
        QVERIFY(!sameCaseFolded(u"a~", u"a^", CaseMapping::StrictRfc1459));
    }

    void ascii()
    {
        QCOMPARE(foldCase(u"ABC[]\\~z", CaseMapping::Ascii), QString("abc[]\\~z"));
        QVERIFY(!sameCaseFolded(u"[", u"{", CaseMapping::Ascii));
    }

    void tokens()
    {
        QCOMPARE(caseMappingFromToken(u"ascii"), CaseMapping::Ascii);
        QCOMPARE(caseMappingFromToken(u"ASCII"), CaseMapping::Ascii);
        QCOMPARE(caseMappingFromToken(u"rfc1459"), CaseMapping::Rfc1459);
        QCOMPARE(caseMappingFromToken(u"strict-rfc1459"), CaseMapping::StrictRfc1459);
        QCOMPARE(caseMappingFromToken(u"unknown-nonsense"), CaseMapping::Rfc1459);
    }
};

QTEST_GUILESS_MAIN(TestCaseMapping)
#include "tst_casemapping.moc"
