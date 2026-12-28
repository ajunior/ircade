#pragma once

#include "isupport.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace ircade {

struct ModeChange
{
    QChar mode;
    bool set = true;
    QString arg;          // empty when the mode takes no argument
    bool isPrefix = false; // true for status modes (o/v/...) — arg is a nick
};

// Parse a channel MODE parameter list ("+ov-b nick1 nick2 mask" split into
// params) using the server's CHANMODES/PREFIX rules. Unknown modes are treated
// as argument-less rather than guessed at.
QList<ModeChange> parseModeChanges(const Isupport &isupport, const QStringList &params);

} // namespace ircade
