#include "mslparser.h"

#include <QStringList>

namespace ircade::msl {

namespace {

// Cursor over script text with helpers for balanced-group extraction.
class Cursor
{
public:
    explicit Cursor(const QString &text) : m_text(text) {}

    bool atEnd() const { return m_pos >= m_text.size(); }
    QChar peek() const { return atEnd() ? QChar() : m_text.at(m_pos); }
    qsizetype pos() const { return m_pos; }
    void seek(qsizetype pos) { m_pos = pos; }
    const QString &text() const { return m_text; }

    void skipInlineSpace()
    {
        while (!atEnd() && (peek() == u' ' || peek() == u'\t'))
            ++m_pos;
    }

    // Skip whitespace, newlines and statement separators between statements.
    void skipSeparators()
    {
        while (!atEnd()) {
            const QChar c = peek();
            if (c == u' ' || c == u'\t' || c == u'\r' || c == u'\n' || c == u'|')
                ++m_pos;
            else
                break;
        }
    }

    QChar take()
    {
        return atEnd() ? QChar() : m_text.at(m_pos++);
    }

    // At an opening delimiter, return the substring inside the matching close
    // and advance past it. Honours nesting. If unbalanced, consumes to end.
    QString takeBalanced(QChar open, QChar close)
    {
        // caller guarantees peek() == open
        ++m_pos; // consume open
        const qsizetype start = m_pos;
        int depth = 1;
        while (!atEnd()) {
            const QChar c = m_text.at(m_pos);
            if (c == open)
                ++depth;
            else if (c == close) {
                --depth;
                if (depth == 0) {
                    const QString inner = m_text.mid(start, m_pos - start);
                    ++m_pos; // consume close
                    return inner;
                }
            }
            ++m_pos;
        }
        return m_text.mid(start); // unbalanced: take the rest
    }

    // Read a bare command/keyword word (up to space or separator).
    QString takeWord()
    {
        const qsizetype start = m_pos;
        while (!atEnd()) {
            const QChar c = peek();
            if (c == u' ' || c == u'\t' || c == u'\r' || c == u'\n' || c == u'|'
                || c == u'(' || c == u'{')
                break;
            ++m_pos;
        }
        return m_text.mid(start, m_pos - start);
    }

    // Read the remainder of the current statement (to newline or '|' at depth 0).
    QString takeStatementLine()
    {
        const qsizetype start = m_pos;
        int paren = 0, brace = 0, bracket = 0;
        while (!atEnd()) {
            const QChar c = peek();
            if (c == u'(')
                ++paren;
            else if (c == u')' && paren > 0)
                --paren;
            else if (c == u'{')
                ++brace;
            else if (c == u'}' && brace > 0)
                --brace;
            else if (c == u'[')
                ++bracket;
            else if (c == u']' && bracket > 0)
                --bracket;
            else if ((c == u'\n' || c == u'\r' || c == u'|') && paren == 0 && brace == 0
                     && bracket == 0)
                break;
            ++m_pos;
        }
        return m_text.mid(start, m_pos - start).trimmed();
    }

private:
    const QString &m_text;
    qsizetype m_pos = 0;
};

bool keywordIs(const QString &word, const char *kw)
{
    return word.compare(QLatin1String(kw), Qt::CaseInsensitive) == 0;
}

Block parseStatements(Cursor &cur, bool topLevel);

// Parse one { ... } block that starts at the cursor's '{'; returns its contents.
Block parseBraceBlock(Cursor &cur)
{
    if (cur.peek() != u'{')
        return {};
    const QString inner = cur.takeBalanced(u'{', u'}');
    Cursor sub(inner);
    return parseStatements(sub, false);
}

Statement parseIf(Cursor &cur)
{
    Statement stmt;
    stmt.kind = Statement::Kind::If;
    cur.skipInlineSpace();
    if (cur.peek() == u'(')
        stmt.condition = cur.takeBalanced(u'(', u')').trimmed();
    cur.skipSeparators();
    if (cur.peek() == u'{')
        stmt.body = parseBraceBlock(cur);

    // Trailing elseif* / else, possibly across newlines.
    while (true) {
        const qsizetype save = cur.pos();
        cur.skipSeparators();
        const QString word = cur.takeWord();
        if (keywordIs(word, "elseif")) {
            cur.skipInlineSpace();
            QString cond;
            if (cur.peek() == u'(')
                cond = cur.takeBalanced(u'(', u')').trimmed();
            cur.skipSeparators();
            Block block;
            if (cur.peek() == u'{')
                block = parseBraceBlock(cur);
            stmt.elifs.emplace_back(cond, std::move(block));
        } else if (keywordIs(word, "else")) {
            cur.skipSeparators();
            if (cur.peek() == u'{')
                stmt.elseBody = parseBraceBlock(cur);
            stmt.hasElse = true;
            break;
        } else {
            cur.seek(save); // not an else-chain continuation
            break;
        }
    }
    return stmt;
}

Statement parseWhile(Cursor &cur)
{
    Statement stmt;
    stmt.kind = Statement::Kind::While;
    cur.skipInlineSpace();
    if (cur.peek() == u'(')
        stmt.condition = cur.takeBalanced(u'(', u')').trimmed();
    cur.skipSeparators();
    if (cur.peek() == u'{')
        stmt.body = parseBraceBlock(cur);
    return stmt;
}

Block parseStatements(Cursor &cur, bool topLevel)
{
    Q_UNUSED(topLevel);
    Block block;
    while (true) {
        cur.skipSeparators();
        if (cur.atEnd())
            break;

        // Label: ":name" (only when the colon begins a statement).
        if (cur.peek() == u':') {
            cur.take();
            Statement label;
            label.kind = Statement::Kind::Label;
            label.text = cur.takeWord().trimmed();
            block.push_back(std::move(label));
            continue;
        }

        // Look ahead for a control keyword.
        const qsizetype save = cur.pos();
        const QString word = cur.takeWord();
        if (keywordIs(word, "if")) {
            block.push_back(parseIf(cur));
            continue;
        }
        if (keywordIs(word, "while")) {
            block.push_back(parseWhile(cur));
            continue;
        }

        // Plain command: the rest of the statement line.
        cur.seek(save);
        Statement cmd;
        cmd.kind = Statement::Kind::Command;
        cmd.text = cur.takeStatementLine();
        if (!cmd.text.isEmpty())
            block.push_back(std::move(cmd));
    }
    return block;
}

} // namespace

Block parseBlock(const QString &text)
{
    Cursor cur(text);
    return parseStatements(cur, false);
}

std::vector<Definition> parseScript(const QString &text, QStringList *errors)
{
    std::vector<Definition> defs;
    Cursor cur(text);

    while (true) {
        cur.skipSeparators();
        if (cur.atEnd())
            break;

        // Skip full-line comments (mSL uses ';' at line start).
        if (cur.peek() == u';') {
            cur.takeStatementLine();
            continue;
        }

        const QString head = cur.takeWord();

        if (keywordIs(head, "alias")) {
            cur.skipInlineSpace();
            Definition def;
            def.kind = Definition::Kind::Alias;
            def.name = cur.takeWord().trimmed().toLower();
            cur.skipSeparators();
            if (cur.peek() == u'{')
                def.body = parseBraceBlock(cur);
            if (!def.name.isEmpty())
                defs.push_back(std::move(def));
            continue;
        }

        if (keywordIs(head, "menu")) {
            cur.skipInlineSpace();
            Definition def;
            def.kind = Definition::Kind::Menu;
            // "menu <context>[,<context>...] { items }" — keep the first context.
            const QString contexts = cur.takeWord().trimmed();
            def.menuContext = contexts.section(u',', 0, 0).toLower();
            cur.skipSeparators();
            QString bodyText;
            if (cur.peek() == u'{')
                bodyText = cur.takeBalanced(u'{', u'}');
            // Each non-empty line is "label:command"; leading dots set depth.
            const QStringList lines = bodyText.split(u'\n');
            for (const QString &rawLine : lines) {
                QString line = rawLine.trimmed();
                if (line.isEmpty())
                    continue;
                MenuItem item;
                while (item.depth < line.size() && line.at(item.depth) == u'.')
                    ++item.depth;
                line = line.mid(item.depth);
                const qsizetype colon = line.indexOf(u':');
                if (colon < 0) {
                    item.label = line.trimmed();
                } else {
                    item.label = line.left(colon).trimmed();
                    item.command = line.mid(colon + 1).trimmed();
                }
                if (!item.label.isEmpty())
                    def.menuItems.push_back(std::move(item));
            }
            if (!def.menuContext.isEmpty())
                defs.push_back(std::move(def));
            continue;
        }

        if (keywordIs(head, "on")) {
            cur.skipInlineSpace();
            // on <level>:<EVENT>:[matchtext:]{ ... }
            // Read up to the '{' as the header, split on ':'.
            const qsizetype headerStart = cur.pos();
            while (!cur.atEnd() && cur.peek() != u'{' && cur.peek() != u'\n')
                cur.take();
            const QString header = cur.text().mid(headerStart, cur.pos() - headerStart).trimmed();
            QStringList parts = header.split(u':');
            for (QString &p : parts)
                p = p.trimmed();
            while (!parts.isEmpty() && parts.last().isEmpty())
                parts.removeLast(); // drop the trailing empty from the ':' before '{'

            Definition def;
            def.kind = Definition::Kind::Event;
            if (parts.size() >= 2) {
                def.level = parts.at(0);
                def.name = parts.at(1).toUpper();
                const QStringList fields = parts.mid(2);
                // Only some events carry a matchtext field before the target;
                // the rest have just a target (channel / "#" / "?" / "*").
                static const QStringList matchTextEvents = {
                    QStringLiteral("TEXT"),      QStringLiteral("ACTION"),
                    QStringLiteral("NOTICE"),    QStringLiteral("CTCP"),
                    QStringLiteral("CTCPREPLY"), QStringLiteral("INPUT"),
                    QStringLiteral("WALLOPS"),
                };
                if (matchTextEvents.contains(def.name)) {
                    def.matchText = fields.value(0);
                    def.target = fields.value(1);
                } else {
                    def.target = fields.value(0);
                }
            }
            cur.skipSeparators();
            if (cur.peek() == u'{')
                def.body = parseBraceBlock(cur);
            if (!def.name.isEmpty())
                defs.push_back(std::move(def));
            continue;
        }

        // Unknown top-level construct: skip its line (and any following block).
        if (errors)
            *errors += QStringLiteral("Skipped unrecognized line: %1").arg(head);
        cur.takeStatementLine();
        cur.skipSeparators();
        if (cur.peek() == u'{')
            cur.takeBalanced(u'{', u'}');
    }
    return defs;
}

} // namespace ircade::msl
