#include "ignorelist.h"
#include "textutil.h"

#include <QElapsedTimer>
#include <QTest>

using namespace ircade;

class TestIgnoreList : public QObject
{
    Q_OBJECT

private slots:
    void bareNickBecomesMask()
    {
        IgnoreList list;
        QVERIFY(list.add("spammer"));
        QCOMPARE(list.masks(), QStringList{"spammer!*@*"});
        QVERIFY(list.matches("spammer!x@anywhere.net"));
        QVERIFY(list.matches("SPAMMER!other@else.org")); // case-insensitive
        QVERIFY(!list.matches("spammer2!x@anywhere.net"));
    }

    void hostMasks()
    {
        IgnoreList list;
        list.add("*!*@*.bad.example");
        QVERIFY(list.matches("anyone!user@host.bad.example"));
        QVERIFY(!list.matches("anyone!user@good.example"));

        list.add("*@10.0.0.?");
        QVERIFY(list.matches("nick!u@10.0.0.5"));
        QVERIFY(!list.matches("nick!u@10.0.0.55"));
    }

    void pathologicalMaskDoesNotBlowUp()
    {
        // A mask that would cause catastrophic backtracking under a naive
        // "*"→".*" regex, matched against a long non-matching hostmask. The
        // linear matcher must return (near-instantly) instead of hanging.
        IgnoreList list;
        list.add("*a*a*a*a*a*a*a*a*a*a*a*b");
        QElapsedTimer t;
        t.start();
        QVERIFY(!list.matches("evil!user@" + QString(60, u'a')));
        QVERIFY2(t.elapsed() < 1000, "wildcard match took too long — possible ReDoS");
    }

    void regexMetacharsAreLiteral()
    {
        IgnoreList list;
        list.add("we[i]rd!*@*"); // brackets are valid nick chars, not regex
        QVERIFY(list.matches("we[i]rd!u@h"));
        QVERIFY(!list.matches("weird!u@h"));
    }

    void addRemoveDedup()
    {
        IgnoreList list;
        QVERIFY(list.add("x"));
        QVERIFY(!list.add("X")); // dup, case-insensitive
        QVERIFY(list.remove("x!*@*"));
        QVERIFY(list.isEmpty());
        QVERIFY(!list.remove("x"));
        QVERIFY(!list.add("   "));
    }

    void stripFormattingCodes()
    {
        QCOMPARE(stripFormatting(QStringLiteral("\x02") + "bold" + QStringLiteral("\x0F")),
                 QString("bold"));
        QCOMPARE(stripFormatting(QStringLiteral("\x03") + "04red text"), QString("red text"));
        QCOMPARE(stripFormatting(QStringLiteral("\x03") + "04,01fg bg"), QString("fg bg"));
        QCOMPARE(stripFormatting(QStringLiteral("a\x1B[2Jb")), QString("a[2Jb")); // ESC gone
        QCOMPARE(stripFormatting(QStringLiteral("tab\there")), QString("tab\there"));
    }

    void sanitizeForDisplayKeepsFormattingDropsEscapes()
    {
        // mIRC formatting codes survive so IrcTextView can still render them…
        const QString bold = QStringLiteral("\x02") + "hi" + QStringLiteral("\x0F");
        QCOMPARE(sanitizeForDisplay(bold), bold);
        const QString colour = QStringLiteral("\x03") + "04red";
        QCOMPARE(sanitizeForDisplay(colour), colour);
        QCOMPARE(sanitizeForDisplay(QStringLiteral("tab\there")), QString("tab\there"));

        // …but terminal-dangerous controls are removed.
        QCOMPARE(sanitizeForDisplay(QStringLiteral("a\x1B[2Jb")), QString("a[2Jb")); // ESC
        QCOMPARE(sanitizeForDisplay(QString(QChar(0x9B)) + "6n"), QString("6n"));    // CSI
        QCOMPARE(sanitizeForDisplay(QStringLiteral("x") + QChar(0x07) + QStringLiteral("y")),
                 QString("xy"));                                                     // BEL
        QCOMPARE(sanitizeForDisplay(QStringLiteral("x") + QChar(0x7F) + QStringLiteral("y")),
                 QString("xy"));                                                     // DEL
    }
};

QTEST_GUILESS_MAIN(TestIgnoreList)
#include "tst_ignorelist.moc"
