#pragma once

#include <QString>
#include <QStringList>

namespace ircade::msl {

// The bridge between the mSL interpreter and the running client. The engine is
// otherwise self-contained and testable; anything that touches the network, the
// UI, the clock or the filesystem goes through this interface so a test can
// supply a fake. Implementations must treat all arguments as untrusted.
class Host
{
public:
    virtual ~Host() = default;

    // Output a line to a target window (empty target = the active window).
    virtual void echo(const QString &target, const QString &text) = 0;
    // Send PRIVMSG / an action / a NOTICE / a raw line to the current network.
    virtual void sendMessage(const QString &target, const QString &text) = 0;
    virtual void sendAction(const QString &target, const QString &text) = 0;
    virtual void sendNotice(const QString &target, const QString &text) = 0;
    virtual void sendRaw(const QString &line) = 0;

    // Ambient context identifiers ($me, $nick, $chan, $network, $target, ...).
    // Values reflect the event or command currently being handled.
    virtual QString me() const = 0;
    virtual QString activeTarget() const = 0; // $chan or query — the focused buffer
    virtual QString network() const = 0;

    // Persist a global %variable across script runs (empty value = unset).
    // Local variables never reach the host; only /set-style globals do.
    virtual void persistGlobal(const QString &name, const QString &value) = 0;
    virtual QString loadGlobal(const QString &name) const = 0;
    virtual QStringList globalNames() const = 0;

    // Schedule `command` to run `reps` times (0 = forever) every intervalMs.
    // The host owns the timer and re-enters the engine to run the command.
    // A default no-op keeps the engine usable without timer support.
    virtual void scheduleTimer(const QString &name, int reps, int intervalMs,
                               const QString &command)
    {
        Q_UNUSED(name);
        Q_UNUSED(reps);
        Q_UNUSED(intervalMs);
        Q_UNUSED(command);
    }
    virtual void killTimer(const QString &name) { Q_UNUSED(name); }

    // Text file I/O (/write, $read, $lines). The host is responsible for
    // confining `file` to a script sandbox directory and sanitizing the name
    // (security.md §7); the engine passes peer/script-supplied names straight
    // through, so a Host that does not sandbox must refuse. lineNum is 1-based;
    // 0 means append (write) or "line count" (read helpers).
    virtual void fileWrite(const QString &file, const QString &text, int lineNum)
    {
        Q_UNUSED(file);
        Q_UNUSED(text);
        Q_UNUSED(lineNum);
    }
    virtual QString fileRead(const QString &file, int lineNum) const
    {
        Q_UNUSED(file);
        Q_UNUSED(lineNum);
        return {};
    }
    virtual int fileLines(const QString &file) const
    {
        Q_UNUSED(file);
        return 0;
    }

    // INI files (/writeini, $readini, /remini). Same sandbox contract as above.
    virtual void iniWrite(const QString &file, const QString &section, const QString &item,
                          const QString &value)
    {
        Q_UNUSED(file);
        Q_UNUSED(section);
        Q_UNUSED(item);
        Q_UNUSED(value);
    }
    virtual QString iniRead(const QString &file, const QString &section,
                            const QString &item) const
    {
        Q_UNUSED(file);
        Q_UNUSED(section);
        Q_UNUSED(item);
        return {};
    }
    virtual void iniRemove(const QString &file, const QString &section, const QString &item)
    {
        Q_UNUSED(file);
        Q_UNUSED(section);
        Q_UNUSED(item);
    }

    // Script TCP sockets (/sockopen /sockwrite /sockclose /sockread, $sock).
    // These give a script raw network access, so the host MUST gate them behind
    // an explicit per-user permission and refuse otherwise (security.md §7).
    // The host drives on SOCKOPEN/SOCKREAD/SOCKCLOSE events back into the engine.
    virtual void sockOpen(const QString &name, const QString &host, quint16 port)
    {
        Q_UNUSED(name);
        Q_UNUSED(host);
        Q_UNUSED(port);
    }
    virtual void sockWrite(const QString &name, const QString &data, bool newline)
    {
        Q_UNUSED(name);
        Q_UNUSED(data);
        Q_UNUSED(newline);
    }
    virtual void sockClose(const QString &name) { Q_UNUSED(name); }
    virtual bool sockExists(const QString &name) const
    {
        Q_UNUSED(name);
        return false;
    }
    // Return the line currently delivered by the SOCKREAD event (once), or empty.
    virtual QString sockReadLine(const QString &name)
    {
        Q_UNUSED(name);
        return {};
    }
};

} // namespace ircade::msl
