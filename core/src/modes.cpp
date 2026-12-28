#include "modes.h"

namespace ircade {

QList<ModeChange> parseModeChanges(const Isupport &isupport, const QStringList &params)
{
    QList<ModeChange> changes;
    if (params.isEmpty())
        return changes;

    const Isupport::ChanModes cm = isupport.chanModes();
    int argIndex = 1;
    bool set = true;

    for (const QChar c : params.first()) {
        if (c == u'+') {
            set = true;
            continue;
        }
        if (c == u'-') {
            set = false;
            continue;
        }

        ModeChange change;
        change.mode = c;
        change.set = set;
        change.isPrefix = isupport.prefixModes().contains(c);

        const bool takesArg = change.isPrefix || cm.listModes.contains(c)
            || cm.paramModes.contains(c) || (set && cm.setParamModes.contains(c));
        if (takesArg && argIndex < params.size())
            change.arg = params.at(argIndex++);

        changes.append(change);
    }
    return changes;
}

} // namespace ircade
