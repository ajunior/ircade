#pragma once

#include <QString>

#include <memory>
#include <vector>

namespace ircade::msl {

// A parsed mSL statement tree. mSL statements are separated by newlines or '|'
// at brace/paren depth zero; blocks are delimited by { }. Control keywords
// (if/elseif/else/while) take a (condition) and a { block }.
struct Statement;
using Block = std::vector<Statement>;

struct Statement
{
    enum class Kind { Command, If, While, Label };

    Kind kind = Kind::Command;

    // Command: the whole command line (still unexpanded). Label: the label name.
    QString text;

    // If / While: the raw condition text between the parentheses.
    QString condition;

    // If: the "then" block. While: the loop body.
    Block body;

    // If: elseif branches (condition + block), then an optional else block.
    std::vector<std::pair<QString, Block>> elifs;
    Block elseBody;
    bool hasElse = false;
};

// One popup menu item: a label at some indent depth, and the command line to
// run when chosen. A label of "-" is a separator; deeper items form submenus.
struct MenuItem
{
    int depth = 0;      // nesting level from leading dots in the label
    QString label;      // display text ("-" = separator)
    QString command;    // command line after the ':' (empty for submenu parents)
};

// One named alias, event handler, or popup menu parsed from a script file.
struct Definition
{
    enum class Kind { Alias, Event, Menu };
    Kind kind = Kind::Alias;

    QString name;      // alias name (lower-cased) or event type ("TEXT", "JOIN", ...)
    QString matchText; // event matchtext ("*", "!hello", ...); empty for aliases
    QString target;    // event target ("#", "#chan", "?", "*"); empty for aliases
    QString level;     // event level prefix (e.g. "*", "1"); rarely used
    Block body;

    // Menu only: which context ("nicklist", "channel", "status", "menubar", ...)
    // and the flat item list (depth encodes submenu nesting).
    QString menuContext;
    std::vector<MenuItem> menuItems;
};

// Parse the statements inside one block body (no surrounding braces).
Block parseBlock(const QString &text);

// Parse a whole script file into alias/event definitions. Unparseable
// constructs are skipped; `errors` (if given) collects human-readable notes.
std::vector<Definition> parseScript(const QString &text, QStringList *errors = nullptr);

} // namespace ircade::msl
