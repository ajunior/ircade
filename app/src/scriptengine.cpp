#include "scriptengine.h"

#include "ctcp.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTextStream>
#include <QTimer>

namespace ircade {

ScriptEngine::ScriptEngine(const QString &sandboxDir, QObject *parent)
    : QObject(parent), m_engine(this)
{
    m_sandboxDir = sandboxDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
            + QStringLiteral("/script-data")
        : sandboxDir;
}

ScriptEngine::~ScriptEngine()
{
    // The QTimer/QTcpSocket inside each job are QObject children of this and are
    // freed by QObject teardown; the plain structs holding them are not.
    qDeleteAll(m_timers);
    qDeleteAll(m_socks);
}

QString ScriptEngine::sandboxPath(const QString &file) const
{
    // Reduce to a safe basename: strip any directory component and characters
    // that could traverse or confuse the filesystem, then place it inside the
    // sandbox. A resolved path outside the sandbox is never returned.
    QString name = file;
    const qsizetype cut = qMax(name.lastIndexOf(u'/'), name.lastIndexOf(u'\\'));
    if (cut >= 0)
        name = name.mid(cut + 1);
    QString cleaned;
    for (const QChar c : name) {
        if (c.unicode() < 0x20 || c == u'/' || c == u'\\' || c == u':' || c == u'*'
            || c == u'?' || c == u'"' || c == u'<' || c == u'>' || c == u'|')
            continue;
        cleaned += c;
    }
    while (cleaned.startsWith(u'.'))
        cleaned.remove(0, 1);
    if (cleaned.isEmpty())
        return {};

    const QDir dir(m_sandboxDir);
    const QString path = dir.absoluteFilePath(cleaned.left(255));
    const QString dirCanon = QDir::cleanPath(dir.absolutePath()) + u'/';
    if (!(QDir::cleanPath(path) + u'/').startsWith(dirCanon))
        return {}; // defence in depth: never escape the sandbox
    return path;
}

void ScriptEngine::setEchoSink(
    std::function<void(Network *, const QString &, const QString &)> sink)
{
    m_echoSink = std::move(sink);
}

QStringList ScriptEngine::loadDirectory(const QString &dir)
{
    m_engine.clear();
    QStringList notes;
    QDir d(dir);
    const QStringList files =
        d.entryList({QStringLiteral("*.mrc"), QStringLiteral("*.msl")}, QDir::Files, QDir::Name);
    for (const QString &name : files) {
        QFile f(d.absoluteFilePath(name));
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        notes += m_engine.loadScript(QString::fromUtf8(f.readAll()));
    }
    return notes;
}

QStringList ScriptEngine::loadSource(const QString &source)
{
    m_engine.clear();
    return m_engine.loadScript(source);
}

void ScriptEngine::setContext(Network *network, const QString &target)
{
    m_ctxNetwork = network;
    m_ctxTarget = target;
}

void ScriptEngine::attachNetwork(Network *network)
{
    network->setEventFilter(
        [this, network](const IrcMessage &msg) { return onMessage(network, msg); });
}

bool ScriptEngine::runUserCommand(Network *network, const QString &target, const QString &line)
{
    setContext(network, target);
    return m_engine.runCommand(line);
}

bool ScriptEngine::runMenuCommand(Network *network, const QString &target,
                                  const QString &command, const QString &selection)
{
    setContext(network, target);
    QHash<QString, QString> vars;
    vars.insert(QStringLiteral("nick"), selection);
    vars.insert(QStringLiteral("chan"), target);
    vars.insert(QStringLiteral("target"), target);
    return m_engine.runCommandWith(command, {selection}, vars);
}

QVariantList ScriptEngine::menuFor(Network *network, const QString &context,
                                   const QString &target, const QString &selection)
{
    setContext(network, target);
    QHash<QString, QString> vars;
    vars.insert(QStringLiteral("nick"), selection);
    vars.insert(QStringLiteral("chan"), target);
    vars.insert(QStringLiteral("target"), target);
    const auto items = m_engine.menuItems(context, {selection}, vars);

    QVariantList out;
    for (const msl::MenuItem &item : items) {
        out.append(QVariantMap{
            {QStringLiteral("label"), item.label},
            {QStringLiteral("command"), item.command},
            {QStringLiteral("depth"), item.depth},
            {QStringLiteral("separator"), item.label == QLatin1String("-")},
        });
    }
    return out;
}

bool ScriptEngine::onMessage(Network *network, const IrcMessage &msg)
{
    const QString &cmd = msg.command;
    const QString nick = msg.nick();
    if (nick.isEmpty() || network->isupport().same(nick, network->nick()))
        return false; // ignore our own echoed traffic and server-sourced lines

    QHash<QString, QString> vars;
    vars.insert(QStringLiteral("nick"), nick);

    if (cmd == QLatin1String("PRIVMSG")) {
        const QString target = msg.param(0);
        const QString text = msg.param(1);
        const bool toChannel = network->isupport().isChannel(target);
        const QString ctxTarget = toChannel ? target : nick;
        vars.insert(QStringLiteral("chan"), toChannel ? target : QString());
        vars.insert(QStringLiteral("target"), ctxTarget);
        setContext(network, ctxTarget);

        if (const auto ctcpMsg = ctcp::parse(text)) {
            if (ctcpMsg->command == QLatin1String("ACTION")) {
                const QStringList params = ctcpMsg->params.split(u' ', Qt::SkipEmptyParts);
                return m_engine.dispatchEvent(QStringLiteral("ACTION"), ctcpMsg->params, params,
                                              vars);
            }
            return false;
        }
        const QStringList params = text.split(u' ', Qt::SkipEmptyParts);
        return m_engine.dispatchEvent(QStringLiteral("TEXT"), text, params, vars);
    }
    if (cmd == QLatin1String("JOIN")) {
        vars.insert(QStringLiteral("chan"), msg.param(0));
        setContext(network, msg.param(0));
        return m_engine.dispatchEvent(QStringLiteral("JOIN"), msg.param(0), {msg.param(0)}, vars);
    }
    if (cmd == QLatin1String("PART")) {
        vars.insert(QStringLiteral("chan"), msg.param(0));
        setContext(network, msg.param(0));
        return m_engine.dispatchEvent(QStringLiteral("PART"), msg.param(0), {msg.param(0)}, vars);
    }
    if (cmd == QLatin1String("NICK")) {
        vars.insert(QStringLiteral("newnick"), msg.param(0));
        setContext(network, QString());
        return m_engine.dispatchEvent(QStringLiteral("NICK"), msg.param(0), {msg.param(0)}, vars);
    }
    if (cmd == QLatin1String("QUIT")) {
        setContext(network, QString());
        return m_engine.dispatchEvent(QStringLiteral("QUIT"), msg.trailing(), {msg.trailing()},
                                      vars);
    }
    return false;
}

// ── msl::Host ────────────────────────────────────────────────────────────────

void ScriptEngine::echo(const QString &target, const QString &text)
{
    if (m_echoSink)
        m_echoSink(m_ctxNetwork, target.isEmpty() ? m_ctxTarget : target, text);
}

void ScriptEngine::sendMessage(const QString &target, const QString &text)
{
    if (m_ctxNetwork && !target.isEmpty())
        m_ctxNetwork->sendMessage(target, text);
}

void ScriptEngine::sendAction(const QString &target, const QString &text)
{
    if (m_ctxNetwork && !target.isEmpty())
        m_ctxNetwork->sendAction(target, text);
}

void ScriptEngine::sendNotice(const QString &target, const QString &text)
{
    if (m_ctxNetwork && !target.isEmpty())
        m_ctxNetwork->sendNotice(target, text);
}

void ScriptEngine::sendRaw(const QString &line)
{
    if (m_ctxNetwork)
        m_ctxNetwork->sendRaw(line);
}

QString ScriptEngine::me() const
{
    return m_ctxNetwork ? m_ctxNetwork->nick() : QString();
}

QString ScriptEngine::network() const
{
    return m_ctxNetwork ? m_ctxNetwork->name() : QString();
}

void ScriptEngine::persistGlobal(const QString &name, const QString &value)
{
    if (value.isEmpty())
        m_globals.remove(name);
    else
        m_globals.insert(name, value);
    emit globalsChanged();
}

void ScriptEngine::scheduleTimer(const QString &name, int reps, int intervalMs,
                                 const QString &command)
{
    QString key = name;
    if (key.isEmpty())
        key = QStringLiteral("_t%1").arg(++m_timerSeq);
    killTimer(key); // replace any existing timer of the same name

    auto *job = new TimerJob;
    job->timer = new QTimer(this);
    job->network = m_ctxNetwork;
    job->target = m_ctxTarget;
    job->command = command;
    job->remaining = reps;
    m_timers.insert(key, job);

    connect(job->timer, &QTimer::timeout, this, [this, key] {
        auto it = m_timers.constFind(key);
        if (it == m_timers.cend())
            return;
        TimerJob *j = it.value();
        setContext(j->network, j->target);
        m_engine.runCommand(j->command);
        if (j->remaining > 0 && --j->remaining == 0)
            killTimer(key);
    });
    job->timer->start(intervalMs);
}

void ScriptEngine::killTimer(const QString &name)
{
    if (TimerJob *job = m_timers.take(name)) {
        if (job->timer)
            job->timer->deleteLater();
        delete job;
    }
}

void ScriptEngine::fileWrite(const QString &file, const QString &text, int lineNum)
{
    const QString path = sandboxPath(file);
    if (path.isEmpty())
        return;
    QDir().mkpath(m_sandboxDir);
    QFile::setPermissions(m_sandboxDir,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    // Guard against a text with embedded newlines smuggling extra lines.
    QString clean = text;
    clean.replace(u'\r', QString()).replace(u'\n', QString());

    if (lineNum <= 0) { // append
        QFile f(path);
        if (f.open(QIODevice::Append | QIODevice::Text)) {
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            QTextStream(&f) << clean << '\n';
        }
        return;
    }
    // Overwrite a specific 1-based line, padding with blanks if needed.
    QStringList lines;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly | QIODevice::Text))
        lines = QString::fromUtf8(in.readAll()).split(u'\n');
    in.close();
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    while (lines.size() < lineNum)
        lines += QString();
    lines[lineNum - 1] = clean;
    QFile out(path);
    if (out.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
        QTextStream(&out) << lines.join(u'\n') << '\n';
    }
}

QString ScriptEngine::fileRead(const QString &file, int lineNum) const
{
    const QString path = sandboxPath(file);
    if (path.isEmpty() || lineNum <= 0)
        return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    const QStringList lines = QString::fromUtf8(f.readAll()).split(u'\n');
    return lineNum <= lines.size() ? lines.at(lineNum - 1) : QString();
}

int ScriptEngine::fileLines(const QString &file) const
{
    const QString path = sandboxPath(file);
    if (path.isEmpty())
        return 0;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return 0;
    QStringList lines = QString::fromUtf8(f.readAll()).split(u'\n');
    if (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    return int(lines.size());
}

void ScriptEngine::iniWrite(const QString &file, const QString &section, const QString &item,
                            const QString &value)
{
    const QString path = sandboxPath(file);
    if (path.isEmpty() || section.isEmpty() || item.isEmpty())
        return;
    QDir().mkpath(m_sandboxDir);
    QSettings ini(path, QSettings::IniFormat);
    ini.setValue(section + u'/' + item, value);
    ini.sync();
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
}

QString ScriptEngine::iniRead(const QString &file, const QString &section,
                              const QString &item) const
{
    const QString path = sandboxPath(file);
    if (path.isEmpty())
        return {};
    QSettings ini(path, QSettings::IniFormat);
    return ini.value(section + u'/' + item).toString();
}

void ScriptEngine::iniRemove(const QString &file, const QString &section, const QString &item)
{
    const QString path = sandboxPath(file);
    if (path.isEmpty())
        return;
    QSettings ini(path, QSettings::IniFormat);
    if (item.isEmpty())
        ini.remove(section);
    else
        ini.remove(section + u'/' + item);
    ini.sync();
}

// ── Script sockets (permission-gated) ────────────────────────────────────────

static constexpr qsizetype MaxSockBuffer = 1 << 20; // 1 MiB cap per socket (§6)

void ScriptEngine::sockOpen(const QString &name, const QString &host, quint16 port)
{
    if (!m_socketsAllowed) {
        echo({}, QStringLiteral("* /sockopen refused: script network access is disabled "
                                "(enable it in Settings if you trust this script)"));
        return;
    }
    if (m_socks.contains(name))
        return; // name in use

    auto *sock = new Sock;
    sock->socket = new QTcpSocket(this);
    m_socks.insert(name, sock);

    connect(sock->socket, &QTcpSocket::connected, this, [this, name] {
        setContext(nullptr, {});
        m_engine.dispatchEvent(QStringLiteral("SOCKOPEN"), name, {},
                               {{QStringLiteral("sockname"), name}});
    });
    connect(sock->socket, &QTcpSocket::readyRead, this, [this, name] { onSockData(name); });
    connect(sock->socket, &QTcpSocket::disconnected, this, [this, name] {
        setContext(nullptr, {});
        m_engine.dispatchEvent(QStringLiteral("SOCKCLOSE"), name, {},
                               {{QStringLiteral("sockname"), name}});
    });
    sock->socket->connectToHost(host, port);
}

void ScriptEngine::onSockData(const QString &name)
{
    Sock *sock = m_socks.value(name);
    if (!sock || !sock->socket)
        return;
    sock->buffer += sock->socket->readAll();
    if (sock->buffer.size() > MaxSockBuffer) {
        sockClose(name);
        return;
    }
    // Deliver each complete line as its own SOCKREAD event; the engine's
    // /sockread pulls the current line, so the script can't loop past the data.
    qsizetype nl;
    while ((nl = sock->buffer.indexOf('\n')) >= 0) {
        QByteArray line = sock->buffer.left(nl);
        if (line.endsWith('\r'))
            line.chop(1);
        sock->buffer.remove(0, nl + 1);
        sock->currentLine = QString::fromUtf8(line);
        setContext(nullptr, {});
        m_engine.dispatchEvent(QStringLiteral("SOCKREAD"), name, {},
                               {{QStringLiteral("sockname"), name}});
        sock->currentLine.clear();
        if (!m_socks.contains(name)) // handler closed the socket
            return;
    }
}

void ScriptEngine::sockWrite(const QString &name, const QString &data, bool newline)
{
    Sock *sock = m_socks.value(name);
    if (!sock || !sock->socket)
        return;
    QByteArray bytes = data.toUtf8();
    if (newline)
        bytes += "\r\n";
    sock->socket->write(bytes);
}

void ScriptEngine::sockClose(const QString &name)
{
    Sock *sock = m_socks.take(name);
    if (!sock)
        return;
    if (sock->socket) {
        sock->socket->disconnect(this); // no SOCKCLOSE re-entry during teardown
        sock->socket->abort();
        sock->socket->deleteLater();
    }
    delete sock;
}

bool ScriptEngine::sockExists(const QString &name) const
{
    return m_socks.contains(name);
}

QString ScriptEngine::sockReadLine(const QString &name)
{
    Sock *sock = m_socks.value(name);
    if (!sock)
        return {};
    const QString line = sock->currentLine;
    sock->currentLine.clear(); // one read per SOCKREAD event
    return line;
}

} // namespace ircade
