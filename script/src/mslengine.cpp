#include "mslengine.h"

#include "mslvalue.h"

#include <QDateTime>
#include <QRandomGenerator>
#include <QRegularExpression>

#include <cmath>

namespace ircade::msl {

namespace {

constexpr int MaxDepth = 100;

bool isVarChar(QChar c)
{
    return c.isLetterOrNumber() || c == u'_';
}

bool isAllDigits(const QString &s)
{
    if (s.isEmpty())
        return false;
    for (const QChar c : s)
        if (!c.isDigit())
            return false;
    return true;
}

// Split on `sep` at bracket/paren depth zero.
QStringList splitTopLevel(const QString &text, QChar sep)
{
    QStringList out;
    int paren = 0, bracket = 0, brace = 0;
    QString cur;
    for (const QChar c : text) {
        if (c == u'(')
            ++paren;
        else if (c == u')' && paren > 0)
            --paren;
        else if (c == u'[')
            ++bracket;
        else if (c == u']' && bracket > 0)
            --bracket;
        else if (c == u'{')
            ++brace;
        else if (c == u'}' && brace > 0)
            --brace;
        if (c == sep && paren == 0 && bracket == 0 && brace == 0) {
            out += cur;
            cur.clear();
        } else {
            cur += c;
        }
    }
    out += cur;
    return out;
}

// Wildcard match with * and ? (case-insensitive), used by iswm and events.
// Linear two-pointer algorithm (O(pattern × text)); immune to the catastrophic
// backtracking a naive "*"→".*" regex suffers on a crafted message (§6).
bool wildcardMatch(const QString &pattern, const QString &text)
{
    if (pattern.isEmpty() || pattern == QLatin1String("*"))
        return true;
    const auto foldEq = [](QChar a, QChar b) { return a.toCaseFolded() == b.toCaseFolded(); };
    qsizetype p = 0, s = 0, star = -1, mark = 0;
    while (s < text.size()) {
        if (p < pattern.size() && (pattern.at(p) == u'?' || foldEq(pattern.at(p), text.at(s)))) {
            ++p;
            ++s;
        } else if (p < pattern.size() && pattern.at(p) == u'*') {
            star = p++;
            mark = s;
        } else if (star >= 0) {
            p = star + 1;
            s = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern.at(p) == u'*')
        ++p;
    return p == pattern.size();
}

// Recursive-descent arithmetic for $calc: + - * / % ^ and parentheses.
class Math
{
public:
    explicit Math(const QString &expr) : m_s(expr) {}
    double eval()
    {
        const double v = parseExpr();
        return v;
    }

private:
    void skip()
    {
        while (m_i < m_s.size() && m_s.at(m_i) == u' ')
            ++m_i;
    }
    double parseExpr()
    {
        double v = parseTerm();
        while (true) {
            skip();
            if (m_i >= m_s.size())
                break;
            const QChar op = m_s.at(m_i);
            if (op == u'+' || op == u'-') {
                ++m_i;
                const double r = parseTerm();
                v = op == u'+' ? v + r : v - r;
            } else {
                break;
            }
        }
        return v;
    }
    double parseTerm()
    {
        double v = parsePower();
        while (true) {
            skip();
            if (m_i >= m_s.size())
                break;
            const QChar op = m_s.at(m_i);
            if (op == u'*' || op == u'/' || op == u'%') {
                ++m_i;
                const double r = parsePower();
                if (op == u'*')
                    v *= r;
                else if (op == u'/')
                    v = r != 0.0 ? v / r : 0.0;
                else
                    v = r != 0.0 ? std::fmod(v, r) : 0.0;
            } else {
                break;
            }
        }
        return v;
    }
    double parsePower()
    {
        double v = parseFactor();
        skip();
        if (m_i < m_s.size() && m_s.at(m_i) == u'^') {
            ++m_i;
            v = std::pow(v, parsePower());
        }
        return v;
    }
    double parseFactor()
    {
        skip();
        if (m_i < m_s.size() && m_s.at(m_i) == u'(') {
            ++m_i;
            const double v = parseExpr();
            skip();
            if (m_i < m_s.size() && m_s.at(m_i) == u')')
                ++m_i;
            return v;
        }
        if (m_i < m_s.size() && (m_s.at(m_i) == u'-' || m_s.at(m_i) == u'+')) {
            const QChar sign = m_s.at(m_i++);
            const double v = parseFactor();
            return sign == u'-' ? -v : v;
        }
        const int start = m_i;
        while (m_i < m_s.size()
               && (m_s.at(m_i).isDigit() || m_s.at(m_i) == u'.'))
            ++m_i;
        return m_s.mid(start, m_i - start).toDouble();
    }

    QString m_s;
    int m_i = 0;
};

} // namespace

// ── Loading ──────────────────────────────────────────────────────────────────

QStringList Engine::loadScript(const QString &source)
{
    QStringList errors;
    const std::vector<Definition> defs = parseScript(source, &errors);
    for (const Definition &def : defs) {
        if (def.kind == Definition::Kind::Alias)
            m_aliases.insert(def.name, def.body);
        else if (def.kind == Definition::Kind::Menu)
            m_menus.insert(def.menuContext, def.menuItems);
        else
            m_events[def.name].append(Event{def.matchText, def.target, def.body});
    }
    return errors;
}

void Engine::addAlias(const QString &name, const QString &body)
{
    m_aliases.insert(name.toLower(), parseBlock(body));
}

void Engine::clear()
{
    m_aliases.clear();
    m_events.clear();
    m_menus.clear();
    m_hash.clear();
}

std::vector<MenuItem> Engine::menuItems(const QString &context, const QStringList &params,
                                        const QHash<QString, QString> &vars)
{
    const auto it = m_menus.constFind(context.toLower());
    if (it == m_menus.cend())
        return {};
    Context ctx;
    ctx.params = params;
    ctx.vars = vars;
    std::vector<MenuItem> out = it.value();
    for (MenuItem &item : out) {
        if (item.label != QLatin1String("-"))
            item.label = expand(item.label, ctx); // labels may contain $1, $nick, ...
    }
    return out;
}

// ── Variables ────────────────────────────────────────────────────────────────

QString Engine::varValue(const QString &name, Context &ctx) const
{
    const auto local = ctx.locals.constFind(name);
    if (local != ctx.locals.cend())
        return local.value();
    return m_host->loadGlobal(name);
}

bool Engine::budget(Context &ctx)
{
    if (ctx.aborted)
        return false;
    if (++ctx.ops > DefaultOpBudget) {
        if (!ctx.aborted) {
            ctx.aborted = true;
            m_host->echo({}, QStringLiteral("* script aborted: instruction budget exceeded"));
        }
        return false;
    }
    return true;
}

// ── Expansion ────────────────────────────────────────────────────────────────

QString Engine::expand(const QString &text, Context &ctx)
{
    if (!budget(ctx))
        return {};

    QString out;
    const int n = int(text.size());
    int i = 0;
    while (i < n) {
        const QChar c = text.at(i);

        if (c == u'%' && i + 1 < n && isVarChar(text.at(i + 1))) {
            int j = i + 1;
            while (j < n && isVarChar(text.at(j)))
                ++j;
            out += varValue(text.mid(i + 1, j - i - 1), ctx);
            i = j;
            continue;
        }

        if (c == u'$') {
            if (i + 1 < n && text.at(i + 1) == u'+') { // concatenation
                while (out.endsWith(u' '))
                    out.chop(1);
                i += 2;
                while (i < n && text.at(i) == u' ')
                    ++i;
                continue;
            }
            int j = i + 1;
            while (j < n && isVarChar(text.at(j)))
                ++j;
            QString name = text.mid(i + 1, j - i - 1);
            if (name.isEmpty()) {
                out += c;
                ++i;
                continue;
            }
            // Numeric parameter ranges: $1-, $2-4
            if (isAllDigits(name) && j < n && text.at(j) == u'-') {
                int k = j + 1;
                while (k < n && text.at(k).isDigit())
                    ++k;
                name += u'-' + text.mid(j + 1, k - j - 1);
                j = k;
            }
            QStringList rawArgs;
            if (j < n && text.at(j) == u'(') {
                int depth = 0, k = j;
                const int start = j + 1;
                for (; k < n; ++k) {
                    if (text.at(k) == u'(')
                        ++depth;
                    else if (text.at(k) == u')' && --depth == 0)
                        break;
                }
                rawArgs = splitTopLevel(text.mid(start, k - start), u',');
                j = (k < n) ? k + 1 : n;
            }
            QString prop;
            if (j < n && text.at(j) == u'.') {
                int k = j + 1;
                while (k < n && isVarChar(text.at(k)))
                    ++k;
                prop = text.mid(j + 1, k - j - 1);
                j = k;
            }
            out += evalIdentifier(name, rawArgs, prop, ctx);
            i = j;
            continue;
        }

        if (c == u'[') { // evaluation bracket
            int depth = 0, k = i;
            const int start = i + 1;
            for (; k < n; ++k) {
                if (text.at(k) == u'[')
                    ++depth;
                else if (text.at(k) == u']' && --depth == 0)
                    break;
            }
            out += expand(text.mid(start, k - start), ctx);
            i = (k < n) ? k + 1 : n;
            continue;
        }

        out += c;
        ++i;
    }
    return out;
}

// ── Identifiers ──────────────────────────────────────────────────────────────

QString Engine::evalIdentifier(const QString &name, const QStringList &rawArgs,
                               const QString &prop, Context &ctx)
{
    Q_UNUSED(prop);
    if (!budget(ctx))
        return {};

    // Positional parameters: $0 $1 ... $N and ranges $N- / $N-M.
    if (isAllDigits(name)) {
        const int idx = name.toInt();
        if (idx == 0)
            return QString::number(ctx.params.size());
        return ctx.params.value(idx - 1);
    }
    if (name.contains(u'-') && isAllDigits(name.section(u'-', 0, 0))) {
        const int from = name.section(u'-', 0, 0).toInt();
        const QString toStr = name.section(u'-', 1, 1);
        const int to = toStr.isEmpty() ? ctx.params.size() : toStr.toInt();
        QStringList slice;
        for (int k = from; k <= to && k <= ctx.params.size(); ++k)
            if (k >= 1)
                slice += ctx.params.value(k - 1);
        return slice.join(u' ');
    }

    const QString id = name.toLower();

    // $iif takes a raw condition and raw branches (lazy evaluation).
    if (id == QLatin1String("iif")) {
        if (rawArgs.size() < 2)
            return {};
        const bool cond = evalCondition(rawArgs.at(0), ctx);
        if (cond)
            return expand(rawArgs.at(1), ctx);
        return rawArgs.size() >= 3 ? expand(rawArgs.at(2), ctx) : QString();
    }

    // Everything else gets expanded arguments.
    QStringList args;
    args.reserve(rawArgs.size());
    for (const QString &a : rawArgs)
        args += expand(a, ctx);
    const QString a0 = args.value(0);

    if (id == QLatin1String("me"))
        return m_host->me();
    if (id == QLatin1String("nick"))
        return ctx.vars.contains(QStringLiteral("nick")) ? ctx.vars.value(QStringLiteral("nick"))
                                                         : m_host->me();
    if (id == QLatin1String("chan"))
        return ctx.vars.contains(QStringLiteral("chan")) ? ctx.vars.value(QStringLiteral("chan"))
                                                         : m_host->activeTarget();
    if (id == QLatin1String("target"))
        return ctx.vars.contains(QStringLiteral("target"))
            ? ctx.vars.value(QStringLiteral("target"))
            : m_host->activeTarget();
    if (id == QLatin1String("network"))
        return m_host->network();
    if (id == QLatin1String("null"))
        return {};
    if (id == QLatin1String("true"))
        return QStringLiteral("$true");
    if (id == QLatin1String("false"))
        return QStringLiteral("$false");
    if (id == QLatin1String("cr"))
        return QStringLiteral("\r");
    if (id == QLatin1String("lf"))
        return QStringLiteral("\n");

    if (id == QLatin1String("len"))
        return QString::number(a0.size());
    if (id == QLatin1String("upper"))
        return a0.toUpper();
    if (id == QLatin1String("lower"))
        return a0.toLower();
    if (id == QLatin1String("left"))
        return a0.left(qMax(0, args.value(1).toInt()));
    if (id == QLatin1String("right"))
        return a0.right(qMax(0, args.value(1).toInt()));
    if (id == QLatin1String("mid")) {
        const int start = qMax(1, args.value(1).toInt()); // 1-based
        const int count = args.size() >= 3 ? args.value(2).toInt() : a0.size();
        return a0.mid(start - 1, count);
    }
    if (id == QLatin1String("replace")) {
        QString s = a0;
        for (int k = 1; k + 1 < args.size(); k += 2)
            s.replace(args.at(k), args.at(k + 1));
        return s;
    }
    if (id == QLatin1String("remove")) {
        QString s = a0;
        for (int k = 1; k < args.size(); ++k)
            s.remove(args.at(k));
        return s;
    }
    if (id == QLatin1String("gettok") || id == QLatin1String("numtok")) {
        const QChar sep = QChar(args.value(id == QLatin1String("gettok") ? 2 : 1).toInt());
        const QStringList toks =
            a0.split(sep, id == QLatin1String("gettok") ? Qt::KeepEmptyParts : Qt::SkipEmptyParts);
        if (id == QLatin1String("numtok"))
            return QString::number(a0.isEmpty() ? 0 : a0.count(sep) + 1);
        int n = args.value(1).toInt();
        if (n < 0)
            n = toks.size() + n + 1; // -1 = last
        return (n >= 1 && n <= toks.size()) ? toks.at(n - 1) : QString();
    }
    if (id == QLatin1String("asc"))
        return a0.isEmpty() ? QString() : QString::number(a0.at(0).unicode());
    if (id == QLatin1String("chr"))
        return QString(QChar(char16_t(a0.toInt())));
    if (id == QLatin1String("calc"))
        return formatNumber(Math(a0).eval());
    if (id == QLatin1String("int"))
        return QString::number(toInteger(a0));
    if (id == QLatin1String("abs"))
        return formatNumber(std::abs(toNumber(a0)));
    if (id == QLatin1String("rand")) {
        const int lo = args.value(0).toInt();
        const int hi = args.value(1).toInt();
        if (hi < lo)
            return QString::number(lo);
        return QString::number(QRandomGenerator::global()->bounded(lo, hi + 1));
    }
    if (id == QLatin1String("str")) {
        const int reps = qMax(0, args.value(1).toInt());
        return a0.repeated(reps);
    }
    if (id == QLatin1String("pos")) {
        // $pos(text, substr, N): 1-based index of the Nth occurrence, 0 if none.
        const QString needle = args.value(1);
        int n = qMax(1, args.value(2).toInt());
        int from = 0, found = -1;
        for (int k = 0; k < n; ++k) {
            found = a0.indexOf(needle, from, Qt::CaseInsensitive);
            if (found < 0)
                break;
            from = found + qMax(1, int(needle.size()));
        }
        return QString::number(found + 1);
    }
    if (id == QLatin1String("count")) {
        const QString needle = args.value(1);
        return QString::number(needle.isEmpty() ? 0 : a0.count(needle, Qt::CaseInsensitive));
    }
    if (id == QLatin1String("istok") || id == QLatin1String("addtok")
        || id == QLatin1String("remtok")) {
        const QChar sep = QChar(args.value(id == QLatin1String("istok") ? 2 : 2).toInt());
        QStringList toks = a0.split(sep, Qt::SkipEmptyParts);
        const QString token = args.value(1);
        if (id == QLatin1String("istok")) {
            for (const QString &t : std::as_const(toks))
                if (t.compare(token, Qt::CaseInsensitive) == 0)
                    return QStringLiteral("$true");
            return QStringLiteral("$false");
        }
        if (id == QLatin1String("addtok")) {
            for (const QString &t : std::as_const(toks))
                if (t.compare(token, Qt::CaseInsensitive) == 0)
                    return a0; // already present
            toks += token;
            return toks.join(sep);
        }
        // remtok
        toks.removeIf([&](const QString &t) { return t.compare(token, Qt::CaseInsensitive) == 0; });
        return toks.join(sep);
    }
    if (id == QLatin1String("strip")) {
        // Drop mIRC formatting codes; a second arg selects which, but we strip all.
        QString s;
        for (int k = 0; k < a0.size(); ++k) {
            const char16_t u = a0.at(k).unicode();
            if (u == 0x03) { // colour code + up to 2+2 digits
                int d = 0;
                while (d < 2 && k + 1 < a0.size() && a0.at(k + 1).isDigit()) { ++k; ++d; }
                if (k + 2 < a0.size() && a0.at(k + 1) == u',' && a0.at(k + 2).isDigit()) {
                    k += 2; d = 1;
                    while (d < 2 && k + 1 < a0.size() && a0.at(k + 1).isDigit()) { ++k; ++d; }
                }
                continue;
            }
            if (u == 0x02 || u == 0x0F || u == 0x16 || u == 0x1D || u == 0x1F)
                continue;
            s += a0.at(k);
        }
        return s;
    }
    if (id == QLatin1String("sockname"))
        return ctx.vars.value(QStringLiteral("sockname"));
    if (id == QLatin1String("sock"))
        return m_host->sockExists(a0) ? a0 : QString();
    if (id == QLatin1String("read")) {
        // $read(file, N) -> line N (1-based); $read(file) -> a random line.
        const int lines = m_host->fileLines(a0);
        int n = args.value(1).toInt();
        if (n <= 0)
            n = lines > 0 ? QRandomGenerator::global()->bounded(1, lines + 1) : 0;
        return m_host->fileRead(a0, n);
    }
    if (id == QLatin1String("lines"))
        return QString::number(m_host->fileLines(a0));
    if (id == QLatin1String("readini"))
        return m_host->iniRead(a0, args.value(1), args.value(2));
    if (id == QLatin1String("hget")) {
        const auto table = m_hash.constFind(a0);
        if (table == m_hash.cend())
            return {};
        if (args.size() < 2)
            return QString::number(table->size());
        return table->value(args.value(1));
    }
    if (id == QLatin1String("regex")) {
        const QString text = args.size() >= 3 ? args.value(1) : args.value(0);
        QString pat = args.size() >= 3 ? args.value(2) : args.value(1);
        QRegularExpression::PatternOptions opts;
        if (pat.startsWith(u'/')) {
            const int last = pat.lastIndexOf(u'/');
            const QString flags = pat.mid(last + 1);
            pat = pat.mid(1, last - 1);
            if (flags.contains(u'i'))
                opts |= QRegularExpression::CaseInsensitiveOption;
        }
        const QRegularExpression re(pat, opts);
        m_regmlGroups.clear();
        int count = 0;
        auto it = re.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            if (count == 0)
                m_regmlGroups = m.capturedTexts(); // groups of the first match
            ++count;
        }
        return QString::number(count);
    }
    if (id == QLatin1String("regml")) {
        const int n = args.value(args.size() - 1).toInt(); // last arg is the index
        return m_regmlGroups.value(n);
    }
    if (id == QLatin1String("time"))
        return QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss"));
    if (id == QLatin1String("date"))
        return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd"));
    if (id == QLatin1String("ctime"))
        return QString::number(QDateTime::currentSecsSinceEpoch());

    // Unknown identifier: mSL yields the empty string.
    return {};
}

// ── Conditions ───────────────────────────────────────────────────────────────

bool Engine::evalCondition(const QString &expr, Context &ctx)
{
    const QString trimmed = expr.trimmed();
    if (trimmed.isEmpty())
        return false;

    // Split on " || " / " && " tokens at depth zero (|| binds looser).
    auto splitOp = [](const QString &s, const QString &op) -> QStringList {
        QStringList parts;
        int depth = 0;
        int last = 0;
        for (int i = 0; i + op.size() <= s.size(); ++i) {
            const QChar c = s.at(i);
            if (c == u'(')
                ++depth;
            else if (c == u')' && depth > 0)
                --depth;
            if (depth == 0 && QStringView(s).mid(i, op.size()) == op) {
                parts += s.mid(last, i - last);
                i += int(op.size()) - 1;
                last = i + 1;
            }
        }
        parts += s.mid(last);
        return parts;
    };

    const QStringList orParts = splitOp(trimmed, QStringLiteral(" || "));
    if (orParts.size() > 1) {
        for (const QString &p : orParts)
            if (evalCondition(p, ctx))
                return true;
        return false;
    }
    const QStringList andParts = splitOp(trimmed, QStringLiteral(" && "));
    if (andParts.size() > 1) {
        for (const QString &p : andParts)
            if (!evalCondition(p, ctx))
                return false;
        return true;
    }

    // Strip a fully-wrapping parenthesis.
    if (trimmed.startsWith(u'(') && trimmed.endsWith(u')')) {
        int depth = 0;
        bool wraps = true;
        for (int i = 0; i < trimmed.size(); ++i) {
            if (trimmed.at(i) == u'(')
                ++depth;
            else if (trimmed.at(i) == u')' && --depth == 0 && i != trimmed.size() - 1) {
                wraps = false;
                break;
            }
        }
        if (wraps)
            return evalCondition(trimmed.mid(1, trimmed.size() - 2), ctx);
    }

    return evalComparison(trimmed, ctx);
}

bool Engine::evalComparison(const QString &expr, Context &ctx)
{
    const QStringList tokens = splitTopLevel(expr, u' ')
                                   .replaceInStrings(QRegularExpression(QStringLiteral("^\\s+$")),
                                                     QString());
    // Rebuild without empty tokens.
    QStringList t;
    for (const QString &tok : tokens)
        if (!tok.trimmed().isEmpty())
            t += tok.trimmed();

    if (t.isEmpty())
        return false;
    if (t.size() == 1)
        return toBool(expand(t.at(0), ctx));
    if (t.size() == 2) {
        const QString op = t.at(1).toLower();
        if (op == QLatin1String("isnum"))
            return isNumeric(expand(t.at(0), ctx));
        return toBool(expand(t.at(0), ctx));
    }

    const QString lhs = expand(t.at(0), ctx);
    const QString op = t.at(1).toLower();
    const QString rhs = expand(QStringList(t.mid(2)).join(u' '), ctx);

    const bool numeric = isNumeric(lhs) && isNumeric(rhs);
    if (op == QLatin1String("==") || op == QLatin1String("="))
        return numeric ? toNumber(lhs) == toNumber(rhs)
                       : lhs.compare(rhs, Qt::CaseInsensitive) == 0;
    if (op == QLatin1String("!=") || op == QLatin1String("<>"))
        return numeric ? toNumber(lhs) != toNumber(rhs)
                       : lhs.compare(rhs, Qt::CaseInsensitive) != 0;
    if (op == QLatin1String("<"))
        return numeric ? toNumber(lhs) < toNumber(rhs) : lhs < rhs;
    if (op == QLatin1String(">"))
        return numeric ? toNumber(lhs) > toNumber(rhs) : lhs > rhs;
    if (op == QLatin1String("<="))
        return numeric ? toNumber(lhs) <= toNumber(rhs) : lhs <= rhs;
    if (op == QLatin1String(">="))
        return numeric ? toNumber(lhs) >= toNumber(rhs) : lhs >= rhs;
    if (op == QLatin1String("isin"))
        return rhs.contains(lhs, Qt::CaseInsensitive);
    if (op == QLatin1String("iswm"))
        return wildcardMatch(rhs, lhs); // lhs matched by wildcard rhs
    if (op == QLatin1String("isnum"))
        return isNumeric(lhs);
    return false;
}

// ── Execution ────────────────────────────────────────────────────────────────

Engine::ExecResult Engine::execBlock(const Block &block, Context &ctx)
{
    for (size_t i = 0; i < block.size(); ++i) {
        if (ctx.aborted || ctx.returned || ctx.halted)
            return {ctx.halted ? Flow::Halt : Flow::Return, {}};
        const ExecResult r = execStatement(block[i], ctx);
        if (r.flow == Flow::Goto) {
            // Resolve within this block; otherwise bubble up.
            bool found = false;
            for (size_t k = 0; k < block.size(); ++k) {
                if (block[k].kind == Statement::Kind::Label
                    && block[k].text.compare(r.gotoLabel, Qt::CaseInsensitive) == 0) {
                    i = k;
                    found = true;
                    break;
                }
            }
            if (!found)
                return r;
        } else if (r.flow != Flow::Normal) {
            return r;
        }
    }
    return {};
}

Engine::ExecResult Engine::execStatement(const Statement &stmt, Context &ctx)
{
    if (!budget(ctx))
        return {Flow::Halt, {}};

    switch (stmt.kind) {
    case Statement::Kind::Label:
        return {};
    case Statement::Kind::Command: {
        ExecResult result;
        execCommand(stmt.text, ctx, result);
        return result;
    }
    case Statement::Kind::If: {
        if (evalCondition(stmt.condition, ctx))
            return execBlock(stmt.body, ctx);
        for (const auto &[cond, block] : stmt.elifs)
            if (evalCondition(cond, ctx))
                return execBlock(block, ctx);
        if (stmt.hasElse)
            return execBlock(stmt.elseBody, ctx);
        return {};
    }
    case Statement::Kind::While: {
        while (evalCondition(stmt.condition, ctx)) {
            if (!budget(ctx))
                return {Flow::Halt, {}};
            const ExecResult r = execBlock(stmt.body, ctx);
            if (r.flow == Flow::Goto || r.flow == Flow::Return || r.flow == Flow::Halt)
                return r;
            if (ctx.aborted || ctx.returned || ctx.halted)
                break;
        }
        return {};
    }
    }
    return {};
}

void Engine::execCommand(const QString &line, Context &ctx, ExecResult &result)
{
    if (!budget(ctx))
        return;

    QString rest = line.trimmed();
    if (rest.isEmpty())
        return;
    if (rest.startsWith(u'/') && !rest.startsWith(QLatin1String("//")))
        rest = rest.mid(1);
    else if (rest.startsWith(QLatin1String("//")))
        rest = rest.mid(1); // "//text" -> literal, handled as a message below

    const QString cmd = rest.section(u' ', 0, 0).toLower();
    const QString rawArgs = rest.section(u' ', 1);

    // Variable commands keep the %name literal; only the value is expanded.
    if (cmd == QLatin1String("set") || cmd == QLatin1String("var")) {
        QString spec = rawArgs.trimmed();
        // optional flags like -s / -u are ignored for now
        while (spec.startsWith(u'-')) {
            spec = spec.section(u' ', 1);
        }
        QString varName = spec.section(u' ', 0, 0);
        QString valuePart = spec.section(u' ', 1);
        if (valuePart.startsWith(QLatin1String("= ")))
            valuePart = valuePart.mid(2);
        else if (valuePart == QLatin1String("="))
            valuePart.clear();
        if (varName.startsWith(u'%'))
            varName = varName.mid(1);
        const QString value = expand(valuePart, ctx);
        if (varName.isEmpty())
            return;
        if (cmd == QLatin1String("var"))
            ctx.locals.insert(varName, value);
        else
            m_host->persistGlobal(varName, value);
        return;
    }
    if (cmd == QLatin1String("unset")) {
        QString varName = rawArgs.trimmed();
        if (varName.startsWith(u'%'))
            varName = varName.mid(1);
        ctx.locals.remove(varName);
        m_host->persistGlobal(varName, QString());
        return;
    }
    if (cmd == QLatin1String("inc") || cmd == QLatin1String("dec")) {
        QString varName = rawArgs.section(u' ', 0, 0);
        const QString byStr = rawArgs.section(u' ', 1);
        if (varName.startsWith(u'%'))
            varName = varName.mid(1);
        const long long by = byStr.isEmpty() ? 1 : toInteger(expand(byStr, ctx));
        long long value = toInteger(varValue(varName, ctx));
        value += (cmd == QLatin1String("inc")) ? by : -by;
        if (ctx.locals.contains(varName))
            ctx.locals.insert(varName, QString::number(value));
        else
            m_host->persistGlobal(varName, QString::number(value));
        return;
    }

    // Control commands.
    if (cmd == QLatin1String("goto")) {
        result = {Flow::Goto, expand(rawArgs, ctx).trimmed()};
        return;
    }
    if (cmd == QLatin1String("return")) {
        ctx.returnValue = expand(rawArgs, ctx);
        ctx.returned = true;
        result = {Flow::Return, {}};
        return;
    }
    if (cmd == QLatin1String("halt") || cmd == QLatin1String("haltdef")) {
        ctx.halted = true;
        result = {Flow::Halt, {}};
        return;
    }

    // Output / messaging commands.
    if (cmd == QLatin1String("echo")) {
        QString a = rawArgs;
        while (a.startsWith(u'-')) // strip -flags (colour, switches)
            a = a.section(u' ', 1);
        QString target;
        QString first = a.section(u' ', 0, 0);
        if (first.startsWith(u'#') || first.startsWith(u'@')) {
            target = first;
            a = a.section(u' ', 1);
        }
        m_host->echo(expand(target, ctx), expand(a, ctx));
        return;
    }
    if (cmd == QLatin1String("say")) {
        m_host->sendMessage(m_host->activeTarget(), expand(rawArgs, ctx));
        return;
    }
    if (cmd == QLatin1String("msg")) {
        m_host->sendMessage(expand(rawArgs.section(u' ', 0, 0), ctx),
                            expand(rawArgs.section(u' ', 1), ctx));
        return;
    }
    if (cmd == QLatin1String("describe")) {
        m_host->sendAction(expand(rawArgs.section(u' ', 0, 0), ctx),
                           expand(rawArgs.section(u' ', 1), ctx));
        return;
    }
    if (cmd == QLatin1String("me")) {
        m_host->sendAction(m_host->activeTarget(), expand(rawArgs, ctx));
        return;
    }
    if (cmd == QLatin1String("notice")) {
        m_host->sendNotice(expand(rawArgs.section(u' ', 0, 0), ctx),
                           expand(rawArgs.section(u' ', 1), ctx));
        return;
    }
    if (cmd == QLatin1String("raw") || cmd == QLatin1String("quote")) {
        m_host->sendRaw(expand(rawArgs, ctx));
        return;
    }

    // Hash tables.
    if (cmd == QLatin1String("hmake")) {
        m_hash[expand(rawArgs.section(u' ', 0, 0), ctx)]; // autovivify
        return;
    }
    if (cmd == QLatin1String("hadd")) {
        QString a = rawArgs;
        while (a.startsWith(u'-'))
            a = a.section(u' ', 1); // ignore -m/-s style flags
        const QString table = expand(a.section(u' ', 0, 0), ctx);
        const QString item = expand(a.section(u' ', 1, 1), ctx);
        const QString value = expand(a.section(u' ', 2), ctx);
        if (!table.isEmpty() && !item.isEmpty())
            m_hash[table].insert(item, value);
        return;
    }
    if (cmd == QLatin1String("hdel")) {
        const QString table = expand(rawArgs.section(u' ', 0, 0), ctx);
        const QString item = expand(rawArgs.section(u' ', 1, 1), ctx);
        if (m_hash.contains(table))
            m_hash[table].remove(item);
        return;
    }
    if (cmd == QLatin1String("hfree")) {
        m_hash.remove(expand(rawArgs.section(u' ', 0, 0), ctx));
        return;
    }

    // Text file write: /write [-l<N>] <file> <text>. -lN overwrites line N;
    // without it the text is appended. The host sandboxes the filename.
    if (cmd == QLatin1String("write")) {
        QString a = rawArgs.trimmed();
        int lineNum = 0;
        while (a.startsWith(u'-')) {
            const QString flag = a.section(u' ', 0, 0);
            if (flag.startsWith(QLatin1String("-l")))
                lineNum = flag.mid(2).toInt();
            a = a.section(u' ', 1);
        }
        const QString file = a.section(u' ', 0, 0);
        const QString text = expand(a.section(u' ', 1), ctx);
        if (!file.isEmpty())
            m_host->fileWrite(expand(file, ctx), text, lineNum);
        return;
    }
    // INI: /writeini <file> <section> <item> <value>, /remini <file> <section> [item].
    if (cmd == QLatin1String("writeini")) {
        m_host->iniWrite(expand(rawArgs.section(u' ', 0, 0), ctx),
                         expand(rawArgs.section(u' ', 1, 1), ctx),
                         expand(rawArgs.section(u' ', 2, 2), ctx),
                         expand(rawArgs.section(u' ', 3), ctx));
        return;
    }
    if (cmd == QLatin1String("remini")) {
        m_host->iniRemove(expand(rawArgs.section(u' ', 0, 0), ctx),
                          expand(rawArgs.section(u' ', 1, 1), ctx),
                          expand(rawArgs.section(u' ', 2, 2), ctx));
        return;
    }

    // Script sockets (permission-gated in the host).
    if (cmd == QLatin1String("sockopen")) {
        const QString name = expand(rawArgs.section(u' ', 0, 0), ctx);
        const QString host = expand(rawArgs.section(u' ', 1, 1), ctx);
        const quint16 port = expand(rawArgs.section(u' ', 2, 2), ctx).toUShort();
        if (!name.isEmpty() && !host.isEmpty() && port != 0)
            m_host->sockOpen(name, host, port);
        return;
    }
    if (cmd == QLatin1String("sockwrite")) {
        QString a = rawArgs.trimmed();
        bool newline = false;
        while (a.startsWith(u'-')) {
            if (a.section(u' ', 0, 0).contains(u'n'))
                newline = true;
            a = a.section(u' ', 1);
        }
        const QString name = expand(a.section(u' ', 0, 0), ctx);
        const QString data = expand(a.section(u' ', 1), ctx);
        if (!name.isEmpty())
            m_host->sockWrite(name, data, newline);
        return;
    }
    if (cmd == QLatin1String("sockclose")) {
        m_host->sockClose(expand(rawArgs.trimmed(), ctx));
        return;
    }
    if (cmd == QLatin1String("sockread")) {
        QString var = rawArgs.trimmed();
        while (var.startsWith(u'-')) // ignore -f/-n style switches
            var = var.section(u' ', 1);
        if (var.startsWith(u'%'))
            var = var.mid(1);
        const QString line = m_host->sockReadLine(ctx.vars.value(QStringLiteral("sockname")));
        if (!var.isEmpty())
            ctx.locals.insert(var, line);
        return;
    }

    // Timers: /timer[name] <reps> <interval-seconds> <command...>, or
    // /timer[name] off to cancel. Delegated to the host's event loop.
    if (cmd.startsWith(QLatin1String("timer"))) {
        const QString name = cmd.mid(5);
        const QString a = rawArgs.trimmed();
        if (a.compare(QLatin1String("off"), Qt::CaseInsensitive) == 0) {
            m_host->killTimer(name);
            return;
        }
        const int reps = a.section(u' ', 0, 0).toInt();
        const int intervalSec = a.section(u' ', 1, 1).toInt();
        const QString command = expand(a.section(u' ', 2), ctx);
        if (!command.isEmpty())
            m_host->scheduleTimer(name, reps, qMax(1, intervalSec) * 1000, command);
        return;
    }

    // User alias?
    if (m_aliases.contains(cmd)) {
        if (ctx.depth >= MaxDepth) {
            ctx.aborted = true;
            m_host->echo({}, QStringLiteral("* script aborted: alias recursion too deep"));
            return;
        }
        Context child;
        child.vars = ctx.vars;
        child.ops = ctx.ops;
        child.depth = ctx.depth + 1;
        const QString expandedArgs = expand(rawArgs, ctx);
        child.params = expandedArgs.isEmpty() ? QStringList()
                                              : expandedArgs.split(u' ', Qt::SkipEmptyParts);
        execBlock(m_aliases.value(cmd), child);
        ctx.ops = child.ops;
        if (child.aborted)
            ctx.aborted = true;
        if (child.halted) {
            ctx.halted = true;
            result = {Flow::Halt, {}};
        }
        return;
    }

    // Unknown command: send it to the server verbatim (mSL behaviour), except a
    // "//text" line which is a literal message to the active window.
    if (line.trimmed().startsWith(QLatin1String("//"))) {
        m_host->sendMessage(m_host->activeTarget(), expand(rest, ctx));
        return;
    }
    m_host->sendRaw(expand(rest, ctx));
}

// ── Public entry points ──────────────────────────────────────────────────────

bool Engine::runCommand(const QString &commandLine)
{
    QString line = commandLine.trimmed();
    if (line.startsWith(u'/') && !line.startsWith(QLatin1String("//")))
        line = line.mid(1);
    const QString cmd = line.section(u' ', 0, 0).toLower();

    static const QStringList builtins = {
        QStringLiteral("set"),    QStringLiteral("var"),      QStringLiteral("unset"),
        QStringLiteral("inc"),    QStringLiteral("dec"),      QStringLiteral("goto"),
        QStringLiteral("return"), QStringLiteral("halt"),     QStringLiteral("haltdef"),
        QStringLiteral("echo"),   QStringLiteral("say"),      QStringLiteral("msg"),
        QStringLiteral("describe"), QStringLiteral("me"),     QStringLiteral("notice"),
        QStringLiteral("raw"),    QStringLiteral("quote"),    QStringLiteral("hmake"),
        QStringLiteral("hadd"),   QStringLiteral("hdel"),     QStringLiteral("hfree"),
        QStringLiteral("write"),  QStringLiteral("writeini"), QStringLiteral("remini"),
        QStringLiteral("sockopen"), QStringLiteral("sockwrite"),
        QStringLiteral("sockclose"), QStringLiteral("sockread"),
    };
    if (!builtins.contains(cmd) && !cmd.startsWith(QLatin1String("timer"))
        && !m_aliases.contains(cmd))
        return false; // let the caller send it to the server

    Context ctx;
    ExecResult result;
    execCommand(commandLine, ctx, result);
    return true;
}

bool Engine::runCommandWith(const QString &commandLine, const QStringList &params,
                            const QHash<QString, QString> &vars)
{
    QString line = commandLine.trimmed();
    if (line.startsWith(u'/') && !line.startsWith(QLatin1String("//")))
        line = line.mid(1);
    Context ctx;
    ctx.params = params;
    ctx.vars = vars;
    ExecResult result;
    execCommand(commandLine, ctx, result);
    return true;
}

bool Engine::dispatchEvent(const QString &type, const QString &matchAgainst,
                           const QStringList &params, const QHash<QString, QString> &vars)
{
    const auto handlers = m_events.constFind(type.toUpper());
    if (handlers == m_events.cend())
        return false;

    bool halted = false;
    for (const Event &event : handlers.value()) {
        if (!event.matchText.isEmpty() && event.matchText != QLatin1String("*")
            && !wildcardMatch(event.matchText, matchAgainst))
            continue;
        Context ctx;
        ctx.params = params;
        ctx.vars = vars;
        execBlock(event.body, ctx);
        if (ctx.halted)
            halted = true;
    }
    return halted;
}

QString Engine::evaluate(const QString &text, const QStringList &params,
                         const QHash<QString, QString> &vars)
{
    Context ctx;
    ctx.params = params;
    ctx.vars = vars;
    return expand(text, ctx);
}

} // namespace ircade::msl
