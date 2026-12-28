#pragma once

#include "mslengine.h"
#include "network.h"

#include <QHash>
#include <QObject>
#include <QPointer>

#include <functional>

namespace ircade {

// Bridges the mSL Engine to the live client: implements msl::Host against a
// "current" network/target that is set immediately before each command run or
// event dispatch, maps incoming IRC messages to mSL events (on TEXT/ACTION/
// JOIN/PART/NICK/QUIT), and routes typed /commands through the engine so user
// aliases work. Global %variables persist via a callback into the config store.
class ScriptEngine : public QObject, public msl::Host
{
    Q_OBJECT

public:
    // sandboxDir confines all script file/INI I/O; a script-supplied filename
    // is reduced to a safe basename inside it (security.md §7). Empty uses the
    // default under the app data dir.
    explicit ScriptEngine(const QString &sandboxDir = {}, QObject *parent = nullptr);
    ~ScriptEngine() override;

    // Where echoed lines go, and how globals are saved.
    void setEchoSink(std::function<void(Network *, const QString &, const QString &)> sink);
    void setGlobals(const QHash<QString, QString> &globals) { m_globals = globals; }
    QHash<QString, QString> globals() const { return m_globals; }

    // Script TCP sockets are refused unless the user has granted network access
    // (security.md §7). Off by default.
    void setSocketsAllowed(bool allowed) { m_socketsAllowed = allowed; }
    bool socketsAllowed() const { return m_socketsAllowed; }

    // Load every *.mrc / *.msl file in dir (replacing current definitions).
    QStringList loadDirectory(const QString &dir);
    QStringList loadSource(const QString &source); // one script blob (for the editor)
    void reset() { m_engine.clear(); }
    QStringList aliasNames() const { return m_engine.aliasNames(); }
    bool hasAlias(const QString &name) const { return m_engine.hasAlias(name); }

    // Observe a network's traffic for event handlers.
    void attachNetwork(Network *network);

    // Route a typed command line through the engine. Returns true if it was a
    // builtin or a user alias (so the caller should not send it to the server).
    bool runUserCommand(Network *network, const QString &target, const QString &line);

    // Popup menu items a script defined for a context ("nicklist"/"channel"),
    // as [{label, command, depth, separator}] with $1 = selection expanded.
    QVariantList menuFor(Network *network, const QString &context, const QString &target,
                         const QString &selection);

    // Run a popup item's command with $1 bound to the selection. Returns true
    // if the engine handled it (builtin/alias).
    bool runMenuCommand(Network *network, const QString &target, const QString &command,
                        const QString &selection);

    // ── msl::Host ────────────────────────────────────────────────────────────
    void echo(const QString &target, const QString &text) override;
    void sendMessage(const QString &target, const QString &text) override;
    void sendAction(const QString &target, const QString &text) override;
    void sendNotice(const QString &target, const QString &text) override;
    void sendRaw(const QString &line) override;
    QString me() const override;
    QString activeTarget() const override { return m_ctxTarget; }
    QString network() const override;
    void persistGlobal(const QString &name, const QString &value) override;
    QString loadGlobal(const QString &name) const override { return m_globals.value(name); }
    QStringList globalNames() const override { return m_globals.keys(); }
    void scheduleTimer(const QString &name, int reps, int intervalMs,
                       const QString &command) override;
    void killTimer(const QString &name) override;
    void fileWrite(const QString &file, const QString &text, int lineNum) override;
    QString fileRead(const QString &file, int lineNum) const override;
    int fileLines(const QString &file) const override;
    void iniWrite(const QString &file, const QString &section, const QString &item,
                  const QString &value) override;
    QString iniRead(const QString &file, const QString &section,
                    const QString &item) const override;
    void iniRemove(const QString &file, const QString &section, const QString &item) override;
    void sockOpen(const QString &name, const QString &host, quint16 port) override;
    void sockWrite(const QString &name, const QString &data, bool newline) override;
    void sockClose(const QString &name) override;
    bool sockExists(const QString &name) const override;
    QString sockReadLine(const QString &name) override;

signals:
    void globalsChanged();

private:
    // Runs the matching event handlers; returns true if a handler called /halt.
    bool onMessage(Network *network, const IrcMessage &msg);
    void setContext(Network *network, const QString &target);
    // Resolve a script-supplied name to a path confined inside m_sandboxDir.
    QString sandboxPath(const QString &file) const;

    struct TimerJob
    {
        QPointer<QTimer> timer;
        QPointer<Network> network;
        QString target;
        QString command;
        int remaining = 0; // 0 = forever
    };

    struct Sock
    {
        QTcpSocket *socket = nullptr;
        QByteArray buffer;      // unframed incoming bytes
        QString currentLine;    // the line the active SOCKREAD event delivers
    };
    void onSockData(const QString &name);

    msl::Engine m_engine;
    QString m_sandboxDir;
    Network *m_ctxNetwork = nullptr;
    QString m_ctxTarget;
    QHash<QString, QString> m_globals;
    QHash<QString, TimerJob *> m_timers;
    QHash<QString, Sock *> m_socks;
    bool m_socketsAllowed = false;
    int m_timerSeq = 0;
    std::function<void(Network *, const QString &, const QString &)> m_echoSink;
};

} // namespace ircade
