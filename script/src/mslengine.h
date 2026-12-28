#pragma once

#include "mslhost.h"
#include "mslparser.h"

#include <QHash>
#include <QString>
#include <QStringList>

#include <functional>

namespace ircade::msl {

// The mSL interpreter: loads scripts (aliases + event handlers), runs command
// lines and dispatches events. Everything-is-a-string semantics, %variables,
// $identifiers, [ ] evaluation brackets, if/elseif/else/while, goto and
// aliases. Side effects go through the Host.
//
// Safety (security.md §7): every run carries an instruction budget so a runaway
// script (infinite while, mutual alias recursion) is aborted instead of hanging
// the client. Nothing here opens sockets or files — those capabilities are
// added by later, permission-gated command modules, not the core engine.
class Engine
{
public:
    static constexpr int DefaultOpBudget = 500000;

    explicit Engine(Host *host) : m_host(host) {}

    // Replace all definitions from one script's source. Returns parse notes.
    QStringList loadScript(const QString &source);
    void addAlias(const QString &name, const QString &body);
    void clear();

    bool hasAlias(const QString &name) const { return m_aliases.contains(name.toLower()); }
    QStringList aliasNames() const { return m_aliases.keys(); }

    // Popup menu items for a context ("nicklist", "channel", ...), with $1 (and
    // ambient vars) expanded against the given selection so labels reflect it.
    std::vector<MenuItem> menuItems(const QString &context, const QStringList &params,
                                    const QHash<QString, QString> &vars);

    // Run a command line (a "/command args" typed line or an alias call). The
    // leading '/' is optional. Returns false if the command was unknown and not
    // an alias (so the caller can fall back to sending it to the server).
    bool runCommand(const QString &commandLine);

    // As runCommand, but with $1.. and ambient vars pre-bound — used for popup
    // menu items where $1 is the selected nick.
    bool runCommandWith(const QString &commandLine, const QStringList &params,
                        const QHash<QString, QString> &vars);

    // Fire an event. Returns true if a handler called /halt (default action
    // should be suppressed — mIRC's $halted semantics). params supplies $1-,
    // vars supplies ambient identifiers ($nick, $chan, $target, ...).
    bool dispatchEvent(const QString &type, const QString &matchAgainst,
                       const QStringList &params, const QHash<QString, QString> &vars);

    // Expand %vars/$identifiers in text using an ad-hoc context (for tests and
    // for the input line's "evaluate this" needs). No command is executed.
    QString evaluate(const QString &text, const QStringList &params = {},
                     const QHash<QString, QString> &vars = {});

    Host *host() const { return m_host; }

private:
    struct Event
    {
        QString matchText;
        QString target;
        Block body;
    };

    // Per-run execution state.
    struct Context
    {
        QStringList params;                 // $1..$N; params[0] unused, $0 = size-1
        QHash<QString, QString> locals;     // %vars from /var (this run only)
        QHash<QString, QString> vars;       // ambient event identifiers
        int ops = 0;
        int depth = 0;                      // alias-call recursion depth
        bool aborted = false;
        bool halted = false;                // /halt was called
        QString returnValue;
        bool returned = false;
    };

    enum class Flow { Normal, Return, Halt, Goto };
    struct ExecResult
    {
        Flow flow = Flow::Normal;
        QString gotoLabel;
    };

    ExecResult execBlock(const Block &block, Context &ctx);
    ExecResult execStatement(const Statement &stmt, Context &ctx);
    void execCommand(const QString &line, Context &ctx, ExecResult &result);

    // Expansion + evaluation.
    QString expand(const QString &text, Context &ctx);
    QString evalIdentifier(const QString &name, const QStringList &rawArgs,
                           const QString &prop, Context &ctx);
    bool evalCondition(const QString &expr, Context &ctx);
    bool evalComparison(const QString &expr, Context &ctx);

    QString varValue(const QString &name, Context &ctx) const;
    bool budget(Context &ctx); // false once the op budget is blown

    Host *m_host;
    QHash<QString, Block> m_aliases;         // name(lower) -> body
    QHash<QString, QList<Event>> m_events;   // TYPE -> handlers
    QHash<QString, QHash<QString, QString>> m_hash; // /hadd hash tables
    QStringList m_regmlGroups;               // capture groups of the last $regex
    QHash<QString, std::vector<MenuItem>> m_menus; // context(lower) -> items
};

} // namespace ircade::msl
