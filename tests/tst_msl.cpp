#include "mslengine.h"
#include "mslvalue.h"

#include <QTest>

using namespace ircade::msl;

// A recording host so tests can see exactly what a script did.
class FakeHost : public Host
{
public:
    QStringList echoes;
    QStringList messages; // "target\ttext"
    QStringList actions;
    QStringList notices;
    QStringList raws;
    QHash<QString, QString> globals;

    void echo(const QString &, const QString &text) override { echoes += text; }
    void sendMessage(const QString &t, const QString &x) override { messages += t + "\t" + x; }
    void sendAction(const QString &t, const QString &x) override { actions += t + "\t" + x; }
    void sendNotice(const QString &t, const QString &x) override { notices += t + "\t" + x; }
    void sendRaw(const QString &l) override { raws += l; }
    QString me() const override { return "myself"; }
    QString activeTarget() const override { return "#chan"; }
    QString network() const override { return "TestNet"; }
    void persistGlobal(const QString &n, const QString &v) override
    {
        if (v.isEmpty())
            globals.remove(n);
        else
            globals.insert(n, v);
    }
    QString loadGlobal(const QString &n) const override { return globals.value(n); }
    QStringList globalNames() const override { return globals.keys(); }
};

class TestMsl : public QObject
{
    Q_OBJECT

    FakeHost host;

    QString eval(const QString &text, const QStringList &params = {},
                 const QHash<QString, QString> &vars = {})
    {
        Engine e(&host);
        return e.evaluate(text, params, vars);
    }

    // Evaluate on an existing engine so accumulated state (hash tables) is seen.
    static QString eval2(Engine &e, const QString &text) { return e.evaluate(text); }

private slots:
    void init() { host = FakeHost(); }

    // ── value helpers ────────────────────────────────────────────────────────
    void valueCoercions()
    {
        QVERIFY(isNumeric("42"));
        QVERIFY(isNumeric("-3.5"));
        QVERIFY(!isNumeric("3abc"));
        QCOMPARE(toInteger("7.9"), 7LL);
        QCOMPARE(formatNumber(4.0), QString("4"));
        QCOMPARE(formatNumber(4.5), QString("4.5"));
        QVERIFY(toBool("1"));
        QVERIFY(!toBool("0"));
        QVERIFY(!toBool(""));
    }

    // ── expansion ────────────────────────────────────────────────────────────
    void paramsAndIdentifiers()
    {
        QCOMPARE(eval("$1 and $2", {"hello", "world"}), QString("hello and world"));
        QCOMPARE(eval("$0", {"a", "b", "c"}), QString("3"));
        QCOMPARE(eval("$2-", {"a", "b", "c", "d"}), QString("b c d"));
        QCOMPARE(eval("$2-3", {"a", "b", "c", "d"}), QString("b c"));
        QCOMPARE(eval("$me"), QString("myself"));
        QCOMPARE(eval("$network"), QString("TestNet"));
    }

    void ambientVars()
    {
        QHash<QString, QString> vars{{"nick", "alice"}, {"chan", "#test"}};
        QCOMPARE(eval("$nick in $chan", {}, vars), QString("alice in #test"));
        QCOMPARE(eval("$chan"), QString("#chan")); // falls back to activeTarget
    }

    void concatenation()
    {
        QCOMPARE(eval("foo $+ bar"), QString("foobar"));
        QCOMPARE(eval("$1 $+ $2", {"ab", "cd"}), QString("abcd"));
        QCOMPARE(eval("x $+ $me $+ y"), QString("xmyselfy"));
    }

    void stringIdentifiers()
    {
        QCOMPARE(eval("$len(hello)"), QString("5"));
        QCOMPARE(eval("$upper(aBc)"), QString("ABC"));
        QCOMPARE(eval("$left(hello,3)"), QString("hel"));
        QCOMPARE(eval("$right(hello,2)"), QString("lo"));
        QCOMPARE(eval("$mid(hello,2,3)"), QString("ell"));
        QCOMPARE(eval("$replace(a-b-c,-,+)"), QString("a+b+c"));
        QCOMPARE(eval("$gettok(a.b.c.d,3,46)"), QString("c")); // 46 = '.'
        QCOMPARE(eval("$numtok(a b c,32)"), QString("3"));     // 32 = space
        QCOMPARE(eval("$gettok(a.b.c,-1,46)"), QString("c"));
    }

    void mathAndNesting()
    {
        QCOMPARE(eval("$calc(2 + 3 * 4)"), QString("14"));
        QCOMPARE(eval("$calc((2 + 3) * 4)"), QString("20"));
        QCOMPARE(eval("$calc(10 / 4)"), QString("2.5"));
        QCOMPARE(eval("$calc(2 ^ 8)"), QString("256"));
        QCOMPARE(eval("$mid(hello,$calc(1+1),2)"), QString("el"));
        QCOMPARE(eval("$len($upper(abcd))"), QString("4"));
    }

    void iif()
    {
        QCOMPARE(eval("$iif(1 == 1,yes,no)"), QString("yes"));
        QCOMPARE(eval("$iif(5 > 9,big,small)"), QString("small"));
        QCOMPARE(eval("$iif($1 isnum,number,text)", {"42"}), QString("number"));
        QCOMPARE(eval("$iif($1 isnum,number,text)", {"abc"}), QString("text"));
    }

    void evaluationBrackets()
    {
        // Brackets force evaluation of their contents; inner spaces are literal.
        QCOMPARE(eval("[$calc(3+4)]"), QString("7"));
        QCOMPARE(eval("a[$calc(1+1)]b"), QString("a2b"));
    }

    // ── commands & control flow ──────────────────────────────────────────────
    void setAndEcho()
    {
        Engine e(&host);
        e.runCommand("set %greeting hello there");
        QCOMPARE(host.globals.value("greeting"), QString("hello there"));
        e.runCommand("echo %greeting");
        QCOMPARE(host.echoes, QStringList{"hello there"});
    }

    void incDec()
    {
        Engine e(&host);
        e.runCommand("set %n 10");
        e.runCommand("inc %n 5");
        QCOMPARE(host.globals.value("n"), QString("15"));
        e.runCommand("dec %n");
        QCOMPARE(host.globals.value("n"), QString("14"));
    }

    void aliasWithParamsAndLocals()
    {
        Engine e(&host);
        e.loadScript("alias greet {\n var %who = $1\n echo hi %who from $me\n }");
        QVERIFY(e.hasAlias("greet"));
        e.runCommand("greet bob");
        QCOMPARE(host.echoes, QStringList{"hi bob from myself"});
    }

    void ifElseChain()
    {
        Engine e(&host);
        e.loadScript(
            "alias grade {\n"
            "  if ($1 >= 90) { echo A }\n"
            "  elseif ($1 >= 80) { echo B }\n"
            "  else { echo F }\n"
            "}");
        e.runCommand("grade 95");
        e.runCommand("grade 85");
        e.runCommand("grade 40");
        QCOMPARE(host.echoes, (QStringList{"A", "B", "F"}));
    }

    void whileLoop()
    {
        Engine e(&host);
        e.loadScript(
            "alias count {\n"
            "  var %i = 1\n"
            "  while (%i <= 3) {\n"
            "    echo line %i\n"
            "    inc %i\n"
            "  }\n"
            "}");
        e.runCommand("count");
        QCOMPARE(host.echoes, (QStringList{"line 1", "line 2", "line 3"}));
    }

    void gotoLabel()
    {
        Engine e(&host);
        e.loadScript(
            "alias jump {\n"
            "  echo start\n"
            "  goto skip\n"
            "  echo middle\n"
            "  :skip\n"
            "  echo end\n"
            "}");
        e.runCommand("jump");
        QCOMPARE(host.echoes, (QStringList{"start", "end"}));
    }

    void conditionOperators()
    {
        Engine e(&host);
        e.loadScript(
            "alias t {\n"
            "  if (abc isin xabcy) { echo isin-yes }\n"
            "  if (hello iswm h*o) { echo wm-yes }\n"
            "  if (3 == 3 && 4 < 5) { echo and-yes }\n"
            "  if (1 == 2 || 9 > 8) { echo or-yes }\n"
            "}");
        e.runCommand("t");
        QCOMPARE(host.echoes, (QStringList{"isin-yes", "wm-yes", "and-yes", "or-yes"}));
    }

    void messagingCommands()
    {
        Engine e(&host);
        e.loadScript("alias hi {\n msg #room hello $1\n me waves\n notice bob psst\n }");
        e.runCommand("hi world");
        QCOMPARE(host.messages, QStringList{"#room\thello world"});
        QCOMPARE(host.actions, QStringList{"#chan\twaves"});
        QCOMPARE(host.notices, QStringList{"bob\tpsst"});
    }

    // ── events ───────────────────────────────────────────────────────────────
    void onTextEventMatchesAndHalts()
    {
        Engine e(&host);
        e.loadScript(
            "on *:TEXT:!hello:#:{\n"
            "  msg $chan hi $nick\n"
            "  halt\n"
            "}");
        QHash<QString, QString> vars{{"nick", "carol"}, {"chan", "#lobby"},
                                     {"target", "#lobby"}};
        const bool halted = e.dispatchEvent("TEXT", "!hello", {"!hello"}, vars);
        QVERIFY(halted);
        QCOMPARE(host.messages, QStringList{"#lobby\thi carol"});
    }

    void onTextEventNoMatch()
    {
        Engine e(&host);
        e.loadScript("on *:TEXT:!ping:#:{ msg $chan pong }");
        const bool halted = e.dispatchEvent("TEXT", "hello world", {"hello world"}, {});
        QVERIFY(!halted);
        QVERIFY(host.messages.isEmpty());
    }

    void onTextWildcardMatch()
    {
        Engine e(&host);
        e.loadScript("on *:TEXT:*badword*:#:{ echo flagged }");
        e.dispatchEvent("TEXT", "that is a badword here", {}, {});
        QCOMPARE(host.echoes, QStringList{"flagged"});
    }

    // ── safety ───────────────────────────────────────────────────────────────
    void runawayLoopIsBudgeted()
    {
        Engine e(&host);
        e.loadScript("alias spin {\n var %i = 1\n while (%i > 0) { inc %i }\n }");
        e.runCommand("spin"); // must return, not hang
        QVERIFY(host.echoes.last().contains("aborted"));
    }

    void aliasRecursionIsBounded()
    {
        Engine e(&host);
        e.loadScript("alias loop {\n loop\n }");
        e.runCommand("loop"); // must not stack-overflow
        QVERIFY(!host.echoes.isEmpty());
    }

    void unknownCommandReportsUnhandled()
    {
        Engine e(&host);
        QCOMPARE(e.runCommand("join #chan"), false); // not a builtin/alias
    }

    // ── Phase 5 breadth: tokens, pos/count, hash tables, regex ───────────────
    void tokenIdentifiers()
    {
        QCOMPARE(eval("$istok(a b c,b,32)"), QString("$true"));
        QCOMPARE(eval("$istok(a b c,z,32)"), QString("$false"));
        QCOMPARE(eval("$addtok(a b,c,32)"), QString("a b c"));
        QCOMPARE(eval("$addtok(a b,a,32)"), QString("a b")); // no dup
        QCOMPARE(eval("$remtok(a b c,b,32)"), QString("a c"));
    }

    void posAndCount()
    {
        QCOMPARE(eval("$pos(hello world,o,1)"), QString("5"));
        QCOMPARE(eval("$pos(hello world,o,2)"), QString("8"));
        QCOMPARE(eval("$pos(hello,z,1)"), QString("0"));
        QCOMPARE(eval("$count(abcabcabc,bc)"), QString("3"));
    }

    void hashTables()
    {
        Engine e(&host);
        e.loadScript(
            "alias remember { hadd users $1 $2- }\n"
            "alias recall { echo $hget(users,$1) }");
        e.runCommand("remember alice online now");
        e.runCommand("recall alice");
        QCOMPARE(host.echoes, QStringList{"online now"});
    }

    void hashDelAndFree()
    {
        Engine e(&host);
        e.runCommand("hadd t a 1");
        e.runCommand("hadd t b 2");
        QCOMPARE(eval2(e, "$hget(t,a)"), QString("1"));
        e.runCommand("hdel t a");
        QCOMPARE(eval2(e, "$hget(t,a)"), QString(""));
        QCOMPARE(eval2(e, "$hget(t,b)"), QString("2"));
        e.runCommand("hfree t");
        QCOMPARE(eval2(e, "$hget(t,b)"), QString(""));
    }

    void regexAndRegml()
    {
        Engine e(&host);
        // $regex returns match count; $regml pulls capture groups of match 1.
        e.loadScript(
            "alias parse {\n"
            "  var %n = $regex($1-,/(\\w+)@(\\w+)/)\n"
            "  echo count %n user $regml(1) host $regml(2)\n"
            "}");
        e.runCommand("parse mail bob@example more");
        QCOMPARE(host.echoes, QStringList{"count 1 user bob host example"});
    }

    void stripFormatting()
    {
        QString bold;
        bold += QChar(0x02);
        bold += QStringLiteral("hi");
        bold += QChar(0x02);
        QCOMPARE(eval(QStringLiteral("$strip(%1)").arg(bold)), QString("hi"));
    }

    void popupMenu()
    {
        Engine e(&host);
        e.loadScript(
            "menu nicklist {\n"
            "  Whois $1:whois $1\n"
            "  -\n"
            "  Kick && ban:kickban $1\n"
            "}");
        QHash<QString, QString> vars{{"nick", "bob"}};
        const auto items = e.menuItems("nicklist", {"bob"}, vars);
        QCOMPARE(int(items.size()), 3);
        QCOMPARE(items[0].label, QString("Whois bob")); // $1 expanded in label
        QCOMPARE(items[0].command, QString("whois $1"));
        QCOMPARE(items[1].label, QString("-"));         // separator preserved
        QCOMPARE(items[2].label, QString("Kick && ban"));
        QVERIFY(e.menuItems("channel", {}, {}).empty()); // unknown context
    }

    void popupSubmenuDepth()
    {
        Engine e(&host);
        e.loadScript(
            "menu channel {\n"
            "  Modes\n"
            "  .Moderated:mode $chan +m\n"
            "  .Invite only:mode $chan +i\n"
            "}");
        const auto items = e.menuItems("channel", {}, {});
        QCOMPARE(int(items.size()), 3);
        QCOMPARE(items[0].depth, 0);
        QCOMPARE(items[1].depth, 1);
        QCOMPARE(items[2].depth, 1);
    }
};

QTEST_GUILESS_MAIN(TestMsl)
#include "tst_msl.moc"
