#include "appcontroller.h"

#include "textutil.h"
#include "userlistmodel.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace ircade {

AppController::AppController(QObject *parent) : AppController(QString(), parent) {}

AppController::AppController(const QString &configPath, QObject *parent)
    : QObject(parent),
      // Real keychain only on the production path (empty configPath). Tests pass
      // a temp path and stay file-only so they never touch the user's keyring.
      m_store(configPath, configPath.isEmpty() ? &m_creds : nullptr)
{
    m_client = new Client(this);
    m_buffers = new BufferListModel(m_client, this);
    m_logger = new Logger(configPath.isEmpty() ? QString()
                                               : configPath + QStringLiteral(".logs"),
                          this);
    m_notifier = new Notifier(this);
    m_dcc = new DccManager(configPath.isEmpty() ? QString()
                                                : configPath + QStringLiteral(".downloads"),
                           this);

    m_scripts = new ScriptEngine(
        configPath.isEmpty() ? QString() : configPath + QStringLiteral(".script-data"), this);
    m_scriptPath = configPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
            + QStringLiteral("/scripts.mrc")
        : configPath + QStringLiteral(".scripts.mrc");
    // Script echoes land in the target buffer (or the server console).
    m_scripts->setEchoSink([this](Network *net, const QString &target, const QString &text) {
        Buffer *buffer = nullptr;
        if (net)
            buffer = target.isEmpty() ? net->serverBuffer() : net->findBuffer(target);
        if (!buffer)
            buffer = currentBuffer();
        if (buffer)
            buffer->appendLine(QStringLiteral("notice"), {}, text);
    });
    {
        QHash<QString, QString> globals;
        const QVariantMap saved = m_store.settings().value(QStringLiteral("scriptGlobals")).toMap();
        for (auto it = saved.cbegin(); it != saved.cend(); ++it)
            globals.insert(it.key(), it.value().toString());
        m_scripts->setGlobals(globals);
    }
    connect(m_scripts, &ScriptEngine::globalsChanged, this, [this] {
        QVariantMap map;
        const auto globals = m_scripts->globals();
        for (auto it = globals.cbegin(); it != globals.cend(); ++it)
            map.insert(it.key(), it.value());
        m_store.setSetting(QStringLiteral("scriptGlobals"), map);
    });
    if (QFile::exists(m_scriptPath)) {
        QFile f(m_scriptPath);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            m_scripts->loadSource(QString::fromUtf8(f.readAll()));
    }

    applySettings();

    connect(m_client, &Client::networkAdded, this, &AppController::watchNetwork);

    // Keep the selection pointing at the same buffer when rows shift.
    connect(m_buffers, &BufferListModel::rowsInserted, this, [this] {
        if (m_currentIndex < 0)
            setCurrentIndex(0);
    });
    connect(m_buffers, &BufferListModel::rowsRemoved, this, [this] {
        if (m_currentIndex >= m_buffers->rowCount())
            setCurrentIndex(m_buffers->rowCount() - 1);
        else
            emit currentChanged(); // same index, possibly different buffer
    });
}

void AppController::watchNetwork(Network *network)
{
    network->setHighlightWords(
        settings().value(QStringLiteral("highlightWords")).toStringList());
    m_logger->attach(network);
    m_scripts->attachNetwork(network);

    connect(network, &Network::dccOffer, this,
            [this](const QString &peerPrefix, const QString &peerNick, const dcc::Offer &offer) {
                const quint64 id = m_dcc->handleOffer(peerPrefix, peerNick, offer);
                if (id == 0)
                    return;
                const DccManager::PendingOffer pending = m_dcc->pendingOffer(id);
                emit dccOfferReceived(id, peerNick, int(offer.type),
                                      dcc::sanitizeFileName(offer.argument), offer.fileSize,
                                      pending.proposedPath);
            });

    connect(network, &Network::highlightReceived, this,
            [this, network](Buffer *buffer, const QString &nick, const QString &text) {
                if (buffer == currentBuffer())
                    return;
                buffer->registerActivity(true);
                m_notifier->notify(QStringLiteral("%1 — %2").arg(nick, buffer->name()),
                                   text);
                Q_UNUSED(network);
            });
    const auto hookBuffer = [this](Buffer *buffer) {
        connect(buffer, &Buffer::lineAppended, this, [this, buffer](const Buffer::Line &line) {
            grabUrls(buffer, line);
            if (buffer == currentBuffer())
                return;
            if (line.kind == QLatin1String("message") || line.kind == QLatin1String("action")
                || line.kind == QLatin1String("notice"))
                buffer->registerActivity(false);
        });
    };
    for (Buffer *buffer : network->buffers())
        hookBuffer(buffer);
    connect(network, &Network::bufferAdded, this, hookBuffer);
}

void AppController::applySettings()
{
    const QVariantMap s = settings();
    m_logger->setEnabled(s.value(QStringLiteral("logging"), false).toBool());
    m_notifier->setEnabled(s.value(QStringLiteral("notifications"), true).toBool());
    const QStringList words = s.value(QStringLiteral("highlightWords")).toStringList();
    for (Network *network : m_client->networks())
        network->setHighlightWords(words);
    m_scripts->setSocketsAllowed(s.value(QStringLiteral("scriptSockets"), false).toBool());
}

void AppController::setSetting(const QString &key, const QVariant &value)
{
    m_store.setSetting(key, value);
    applySettings();
    emit settingsChanged();
}

void AppController::acceptDccSend(quint64 offerId, bool resume)
{
    if (DccTransfer *transfer = m_dcc->acceptSend(offerId, resume))
        transfer->start();
}

void AppController::acceptDccChat(quint64 offerId)
{
    if (DccChat *chat = m_dcc->acceptChat(offerId))
        emit dccChatOpened(chat);
}

void AppController::offerFileToPeer(Network *network, const QString &nick,
                                    const QString &filePath)
{
    // Strip a file:// prefix (drag-and-drop / file picker hand these over).
    QString path = filePath;
    if (path.startsWith(QLatin1String("file://")))
        path = QUrl(path).toLocalFile();

    const QHostAddress local = network->localAddress();
    if (local.isNull()) {
        feedback(QStringLiteral("Can't determine your address for DCC yet — try once connected"));
        return;
    }
    DccTransfer *transfer = m_dcc->offerFile(nick, path);
    if (!transfer) {
        feedback(QStringLiteral("Can't offer %1 (unreadable, or no free port)").arg(path));
        return;
    }
    transfer->start(); // begins listening
    network->sendCtcp(nick, QStringLiteral("DCC"),
                      dcc::buildSend(transfer->fileName(), local, transfer->listenPort(),
                                     transfer->fileSize()));
    feedback(QStringLiteral("Offered %1 to %2 — waiting for them to accept")
                 .arg(transfer->fileName(), nick));
}

void AppController::offerChatToPeer(Network *network, const QString &nick)
{
    const QHostAddress local = network->localAddress();
    if (local.isNull()) {
        feedback(QStringLiteral("Can't determine your address for DCC yet — try once connected"));
        return;
    }
    DccChat *chat = DccChat::listenFor(nick, m_dcc->portLow(), m_dcc->portHigh(), this);
    if (!chat) {
        feedback(QStringLiteral("Couldn't bind a port for DCC chat"));
        return;
    }
    network->sendCtcp(nick, QStringLiteral("DCC"),
                      dcc::buildChat(local, chat->listenPort()));
    feedback(QStringLiteral("Offered a direct chat to %1 — waiting for them to connect").arg(nick));
    emit dccChatOpened(chat);
}

void AppController::grabUrls(Buffer *buffer, const Buffer::Line &line)
{
    if (line.kind != QLatin1String("message") && line.kind != QLatin1String("action")
        && line.kind != QLatin1String("notice") && line.kind != QLatin1String("self"))
        return;
    static const QRegularExpression urlRe(QStringLiteral("https?://[^\\s<>\"']+"));
    auto it = urlRe.globalMatch(line.text);
    bool changed = false;
    while (it.hasNext()) {
        const QString url = it.next().captured(0);
        if (!m_urls.isEmpty()
            && m_urls.last().toMap().value(QStringLiteral("url")).toString() == url)
            continue;
        m_urls.append(QVariantMap{{QStringLiteral("url"), url},
                                  {QStringLiteral("buffer"), buffer->name()},
                                  {QStringLiteral("nick"), line.nick}});
        changed = true;
    }
    if (m_urls.size() > 500)
        m_urls = m_urls.mid(m_urls.size() - 500);
    if (changed)
        emit urlsChanged();
}

void AppController::copyToClipboard(const QString &text) const
{
    if (QClipboard *clipboard = QGuiApplication::clipboard())
        clipboard->setText(text);
}

void AppController::openUrl(const QString &url) const
{
    // Scheme allowlist (security.md §7).
    if (url.startsWith(QLatin1String("http://")) || url.startsWith(QLatin1String("https://")))
        QDesktopServices::openUrl(QUrl(url));
}

void AppController::openHelp()
{
    QString program = QStandardPaths::findExecutable(QStringLiteral("freesbee-help"));
    const QString sibling =
        QCoreApplication::applicationDirPath() + QStringLiteral("/../help/freesbee-help");
    if (program.isEmpty() && QFileInfo(sibling).isExecutable())
        program = sibling;
    if (!program.isEmpty()
        && QProcess::startDetached(program, {QStringLiteral("ircade")}, QDir::homePath())) {
        return;
    }
    // Outside Freesbee (e.g. macOS or standalone Linux), print the built-in
    // command reference into the current buffer instead of failing silently.
    submitInput(QStringLiteral("/help"));
}

void AppController::persistNetworkLists(Network *network)
{
    QVariantMap entry = m_store.networkByName(network->name());
    if (entry.isEmpty())
        return; // ad-hoc network: nothing saved to update
    entry.insert(QStringLiteral("ignore"), network->ignoreList().masks());
    entry.insert(QStringLiteral("notify"), network->notifyList());
    m_store.upsertNetwork(entry);
    emit savedNetworksChanged();
}

void AppController::setCurrentIndex(int index)
{
    if (index < -1 || index >= m_buffers->rowCount())
        return;
    m_currentIndex = index;
    if (Buffer *buffer = currentBuffer())
        buffer->markRead();
    emit currentChanged();
}

void AppController::closeBuffer(int index)
{
    Buffer *buffer = m_buffers->bufferAt(index);
    Network *network = m_buffers->networkAt(index);
    if (buffer && network)
        network->closeBuffer(buffer);
}

void AppController::feedback(const QString &text)
{
    if (Buffer *buffer = currentBuffer())
        buffer->appendLine(QStringLiteral("error"), {}, text);
}

bool AppController::requireNetwork(Network *&network)
{
    network = currentNetwork();
    if (!network) {
        feedback(QStringLiteral("Not attached to a network — use /server <host> first"));
        return false;
    }
    return true;
}

Network *AppController::ensureNetwork(const Network::Config &config)
{
    for (Network *existing : m_client->networks()) {
        if (existing->name().compare(config.name.isEmpty() ? config.connection.host
                                                           : config.name,
                                     Qt::CaseInsensitive) == 0) {
            existing->connectToServer();
            return existing;
        }
    }
    Network *network = m_client->addNetwork(config);
    network->connectToServer();
    return network;
}

void AppController::connectStartupNetworks()
{
    for (const QVariant &entry : m_store.savedNetworks()) {
        const QVariantMap map = entry.toMap();
        if (map.value(QStringLiteral("autoConnect"), false).toBool())
            ensureNetwork(m_store.configForConnect(map.value(QStringLiteral("name")).toString()));
    }
}

void AppController::saveNetwork(const QVariantMap &entry)
{
    m_store.upsertNetwork(entry);
    emit savedNetworksChanged();
}

void AppController::removeSavedNetwork(const QString &name)
{
    m_store.removeNetwork(name);
    emit savedNetworksChanged();
}

void AppController::connectToSaved(const QString &name)
{
    if (m_store.networkByName(name).isEmpty()) {
        feedback(QStringLiteral("No saved network named '%1'").arg(name));
        return;
    }
    // configForConnect resolves the SASL password from the keychain (or file).
    ensureNetwork(m_store.configForConnect(name));
}

void AppController::connectAdHoc(const QString &host, quint16 port, bool tls,
                                 const QString &nick)
{
    Network::Config cfg;
    cfg.connection.host = host;
    cfg.connection.port = port ? port : (tls ? 6697 : 6667);
    cfg.connection.tls = tls;
    cfg.connection.nick = nick.isEmpty() ? QStringLiteral("ircade-user") : nick;
    cfg.connection.altNick = cfg.connection.nick + QStringLiteral("_");
    ensureNetwork(cfg);
}

// ── Input dispatch ──────────────────────────────────────────────────────────

void AppController::submitInput(const QString &text)
{
    if (text.isEmpty())
        return;

    // "/command args"; "//text" is an escaped literal slash message (mIRC).
    if (text.startsWith(u'/') && !text.startsWith(QLatin1String("//"))) {
        const qsizetype sp = text.indexOf(u' ');
        const QString name = (sp < 0 ? text.mid(1) : text.mid(1, sp - 1)).toLower();
        const QString args = sp < 0 ? QString() : text.mid(sp + 1).trimmed();
        runCommand(name, args);
        return;
    }

    const QString message = text.startsWith(QLatin1String("//")) ? text.mid(1) : text;
    Network *network = nullptr;
    if (!requireNetwork(network))
        return;
    Buffer *buffer = currentBuffer();
    if (buffer->bufferType() == Buffer::Type::Server) {
        feedback(QStringLiteral("This is the server console — join a channel or use /msg"));
        return;
    }
    network->sendMessage(buffer->name(), message);
}

void AppController::runCommand(const QString &name, const QString &args)
{
    Network *network = nullptr;
    Buffer *buffer = currentBuffer();
    const QString firstWord = args.section(u' ', 0, 0);
    const QString rest = args.section(u' ', 1);

    const auto isChannelBuffer = [&] {
        if (buffer && buffer->bufferType() == Buffer::Type::Channel)
            return true;
        feedback(QStringLiteral("/%1 needs a channel window").arg(name));
        return false;
    };

    if (name == QLatin1String("server")) {
        if (firstWord.isEmpty()) {
            feedback(QStringLiteral("Usage: /server <host> [port] [nick]"));
            return;
        }
        const quint16 port = quint16(rest.section(u' ', 0, 0).toUInt());
        const QString nick = rest.section(u' ', 1, 1);
        Network *current = currentNetwork();
        connectAdHoc(firstWord, port, true,
                     !nick.isEmpty() ? nick : (current ? current->nick() : QString()));
        return;
    }
    if (name == QLatin1String("connect")) {
        connectToSaved(args);
        return;
    }
    if (name == QLatin1String("close")) {
        closeBuffer(m_currentIndex);
        return;
    }
    if (name == QLatin1String("help")) {
        feedback(QStringLiteral(
            "Commands: /server /connect /join /part /close /msg /query /me /notice /nick "
            "/topic /kick /mode /whois /away /back /ctcp /raw /quit /ignore /unignore "
            "/notify /unnotify /list — anything else is sent to the server as-is"));
        return;
    }

    if (!requireNetwork(network))
        return;

    if (name == QLatin1String("ignore")) {
        if (args.isEmpty()) {
            const QStringList masks = network->ignoreList().masks();
            feedback(masks.isEmpty() ? QStringLiteral("Ignore list is empty")
                                     : QStringLiteral("Ignoring: %1").arg(masks.join(u' ')));
        } else if (network->addIgnore(firstWord)) {
            feedback(QStringLiteral("Now ignoring %1").arg(IgnoreList::normalize(firstWord)));
            persistNetworkLists(network);
        } else {
            feedback(QStringLiteral("Already ignoring %1").arg(firstWord));
        }
        return;
    }
    if (name == QLatin1String("unignore")) {
        if (network->removeIgnore(firstWord)) {
            feedback(QStringLiteral("No longer ignoring %1")
                         .arg(IgnoreList::normalize(firstWord)));
            persistNetworkLists(network);
        } else {
            feedback(QStringLiteral("Not ignoring %1").arg(firstWord));
        }
        return;
    }
    if (name == QLatin1String("notify")) {
        if (args.isEmpty()) {
            const QStringList list = network->notifyList();
            feedback(list.isEmpty() ? QStringLiteral("Notify list is empty")
                                    : QStringLiteral("Watching: %1").arg(list.join(u' ')));
        } else if (network->addNotify(firstWord)) {
            feedback(QStringLiteral("Watching %1").arg(firstWord));
            persistNetworkLists(network);
        }
        return;
    }
    if (name == QLatin1String("unnotify")) {
        if (network->removeNotify(firstWord))
            persistNetworkLists(network);
        feedback(QStringLiteral("No longer watching %1").arg(firstWord));
        return;
    }
    if (name == QLatin1String("list")) {
        network->requestChannelList();
        emit channelListRequested();
        return;
    }
    if (name == QLatin1String("dcc")) {
        const QString sub = firstWord.toLower();
        const QString targetNick = rest.section(u' ', 0, 0);
        const QString filePath = rest.section(u' ', 1);
        if (sub == QLatin1String("send")) {
            if (targetNick.isEmpty() || filePath.isEmpty())
                feedback(QStringLiteral("Usage: /dcc send <nick> <file path>"));
            else
                offerFileToPeer(network, targetNick, filePath);
        } else if (sub == QLatin1String("chat")) {
            if (targetNick.isEmpty())
                feedback(QStringLiteral("Usage: /dcc chat <nick>"));
            else
                offerChatToPeer(network, targetNick);
        } else {
            feedback(QStringLiteral("Usage: /dcc send <nick> <file>  |  /dcc chat <nick>"));
        }
        return;
    }

    if (name == QLatin1String("join") || name == QLatin1String("j")) {
        if (firstWord.isEmpty())
            feedback(QStringLiteral("Usage: /join <#channel> [key]"));
        else
            network->join(firstWord, rest.section(u' ', 0, 0));
    } else if (name == QLatin1String("part")) {
        if (!firstWord.isEmpty() && network->isupport().isChannel(firstWord))
            network->part(firstWord, rest);
        else if (isChannelBuffer())
            network->part(buffer->name(), args);
    } else if (name == QLatin1String("msg")) {
        if (firstWord.isEmpty() || rest.isEmpty())
            feedback(QStringLiteral("Usage: /msg <target> <text>"));
        else
            network->sendMessage(firstWord, rest);
    } else if (name == QLatin1String("query")) {
        if (firstWord.isEmpty()) {
            feedback(QStringLiteral("Usage: /query <nick> [message]"));
            return;
        }
        Buffer *query = network->openQuery(firstWord);
        setCurrentIndex(m_buffers->rowOf(query));
        if (!rest.isEmpty())
            network->sendMessage(firstWord, rest);
    } else if (name == QLatin1String("me")) {
        if (buffer && buffer->bufferType() != Buffer::Type::Server)
            network->sendAction(buffer->name(), args);
        else
            feedback(QStringLiteral("/me needs a channel or query window"));
    } else if (name == QLatin1String("notice")) {
        if (firstWord.isEmpty() || rest.isEmpty())
            feedback(QStringLiteral("Usage: /notice <target> <text>"));
        else
            network->sendNotice(firstWord, rest);
    } else if (name == QLatin1String("nick")) {
        if (firstWord.isEmpty())
            feedback(QStringLiteral("Usage: /nick <newnick>"));
        else
            network->setNick(firstWord);
    } else if (name == QLatin1String("topic")) {
        if (!isChannelBuffer())
            return;
        if (args.isEmpty())
            network->sendRaw(QStringLiteral("TOPIC %1").arg(buffer->name()));
        else
            network->sendRaw(QStringLiteral("TOPIC %1 :%2").arg(buffer->name(), args));
    } else if (name == QLatin1String("kick")) {
        if (!isChannelBuffer())
            return;
        if (firstWord.isEmpty())
            feedback(QStringLiteral("Usage: /kick <nick> [reason]"));
        else
            network->sendRaw(rest.isEmpty()
                                 ? QStringLiteral("KICK %1 %2").arg(buffer->name(), firstWord)
                                 : QStringLiteral("KICK %1 %2 :%3")
                                       .arg(buffer->name(), firstWord, rest));
    } else if (name == QLatin1String("mode")) {
        network->sendRaw(QStringLiteral("MODE %1").arg(args));
    } else if (name == QLatin1String("whois")) {
        network->sendRaw(QStringLiteral("WHOIS %1").arg(firstWord));
    } else if (name == QLatin1String("away")) {
        network->sendRaw(args.isEmpty() ? QStringLiteral("AWAY :away")
                                        : QStringLiteral("AWAY :%1").arg(args));
    } else if (name == QLatin1String("back")) {
        network->sendRaw(QStringLiteral("AWAY"));
    } else if (name == QLatin1String("ctcp")) {
        if (firstWord.isEmpty() || rest.isEmpty()) {
            feedback(QStringLiteral("Usage: /ctcp <nick> <command> [params]"));
            return;
        }
        IrcMessage msg;
        msg.command = QStringLiteral("PRIVMSG");
        msg.params = {firstWord, ctcp::wrap(rest.section(u' ', 0, 0).toUpper(),
                                            rest.section(u' ', 1))};
        network->sendRaw(QString::fromUtf8(msg.serialized().chopped(2)));
    } else if (name == QLatin1String("raw") || name == QLatin1String("quote")) {
        network->sendRaw(args);
    } else if (name == QLatin1String("quit")) {
        network->disconnectFromServer(args);
    } else {
        // A user-defined mSL alias takes precedence over the fallthrough.
        const QString target = buffer ? buffer->name() : QString();
        if (m_scripts->runUserCommand(network, target, QStringLiteral("%1 %2").arg(name, args)))
            return;
        // mIRC behaviour: unknown slash commands go to the server verbatim.
        network->sendRaw(args.isEmpty() ? name.toUpper()
                                        : name.toUpper() + QLatin1Char(' ') + args);
    }
}

QVariantList AppController::scriptMenu(const QString &context, const QString &selection)
{
    Network *network = currentNetwork();
    Buffer *buffer = currentBuffer();
    if (!network || !buffer)
        return {};
    return m_scripts->menuFor(network, context, buffer->name(), selection);
}

void AppController::runScriptMenuCommand(const QString &command, const QString &selection)
{
    Network *network = currentNetwork();
    if (!network || command.isEmpty())
        return;
    Buffer *buffer = currentBuffer();
    const QString target = buffer ? buffer->name() : QString();
    m_scripts->runMenuCommand(network, target, command, selection);
}

QString AppController::scriptSource() const
{
    QFile f(m_scriptPath);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString::fromUtf8(f.readAll());
    return {};
}

QStringList AppController::reloadScripts(const QString &source)
{
    QFile f(m_scriptPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        f.write(source.toUtf8());
        f.close();
        QFile::setPermissions(m_scriptPath, QFile::ReadOwner | QFile::WriteOwner);
    }
    return m_scripts->loadSource(source);
}

QVariantList AppController::paletteItems() const
{
    QVariantList out;
    for (int i = 0; i < m_buffers->rowCount(); ++i) {
        const Buffer *buffer = m_buffers->bufferAt(i);
        const Network *network = m_buffers->networkAt(i);
        out.append(QVariantMap{
            {QStringLiteral("label"),
             QStringLiteral("%1 — %2").arg(buffer->name(), network->name())},
            {QStringLiteral("name"), buffer->name()},
            {QStringLiteral("network"), network->name()},
            {QStringLiteral("type"), buffer->bufferTypeInt()},
            {QStringLiteral("unread"), buffer->unreadCount()},
            {QStringLiteral("highlight"), buffer->hasHighlight()},
            {QStringLiteral("idx"), i},
        });
    }
    return out;
}

QStringList AppController::completionsFor(const QString &prefix) const
{
    static const QStringList commands = {
        QStringLiteral("/away"),  QStringLiteral("/back"),   QStringLiteral("/close"),
        QStringLiteral("/connect"), QStringLiteral("/ctcp"), QStringLiteral("/dcc"),
        QStringLiteral("/help"),
        QStringLiteral("/ignore"), QStringLiteral("/join"),  QStringLiteral("/kick"),
        QStringLiteral("/list"),  QStringLiteral("/me"),     QStringLiteral("/mode"),
        QStringLiteral("/msg"),   QStringLiteral("/nick"),   QStringLiteral("/notice"),
        QStringLiteral("/notify"), QStringLiteral("/part"),  QStringLiteral("/query"),
        QStringLiteral("/quit"),  QStringLiteral("/raw"),    QStringLiteral("/server"),
        QStringLiteral("/topic"), QStringLiteral("/unignore"),
        QStringLiteral("/unnotify"), QStringLiteral("/whois"),
    };

    QStringList pool;
    if (prefix.startsWith(u'/')) {
        pool = commands;
    } else {
        if (Buffer *buffer = currentBuffer(); buffer && buffer->users())
            pool += buffer->users()->nicks();
        if (Network *network = currentNetwork())
            for (Buffer *b : network->buffers())
                if (b->bufferType() == Buffer::Type::Channel)
                    pool += b->name();
    }

    QStringList out;
    for (const QString &candidate : std::as_const(pool))
        if (candidate.startsWith(prefix, Qt::CaseInsensitive))
            out += candidate;
    out.sort(Qt::CaseInsensitive);
    return out;
}

} // namespace ircade
