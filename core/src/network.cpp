#include "network.h"

#include "modes.h"
#include "userlistmodel.h"

#include <QDateTime>

namespace ircade {

static const QString KindMessage = QStringLiteral("message");
static const QString KindAction = QStringLiteral("action");
static const QString KindNotice = QStringLiteral("notice");
static const QString KindJoin = QStringLiteral("join");
static const QString KindPart = QStringLiteral("part");
static const QString KindQuit = QStringLiteral("quit");
static const QString KindMode = QStringLiteral("mode");
static const QString KindTopic = QStringLiteral("topic");
static const QString KindKick = QStringLiteral("kick");
static const QString KindNick = QStringLiteral("nick");
static const QString KindError = QStringLiteral("error");
static const QString KindSelf = QStringLiteral("self");

Network::Network(const Config &config, QObject *parent) : QObject(parent), m_cfg(config)
{
    qRegisterMetaType<dcc::Offer>();
    m_nick = config.connection.nick;
    m_ignore.setMasks(config.ignoreMasks);
    m_notifyList = config.notifyNicks;

    m_serverBuffer = new Buffer(Buffer::Type::Server,
                                name().isEmpty() ? QStringLiteral("server") : name(), this);
    m_bufferOrder.append(m_serverBuffer);

    m_conn = new IrcConnection(config.connection);
    m_conn->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_conn, &QObject::deleteLater);

    connect(this, &Network::_openRequested, m_conn, &IrcConnection::open);
    connect(this, &Network::_closeRequested, m_conn, &IrcConnection::close);
    connect(this, &Network::_sendRequested, m_conn, &IrcConnection::send);
    connect(this, &Network::_sendRawRequested, m_conn, &IrcConnection::sendRaw);

    connect(m_conn, &IrcConnection::messageReceived, this, &Network::handleMessage);
    connect(m_conn, &IrcConnection::stateChanged, this, [this](IrcConnection::State s) {
        m_connState = s;
        if (s == IrcConnection::State::Disconnected) {
            m_tlsProtocol.clear();
            m_saslAuthenticated = false;
            if (m_channelListLoading) {
                m_channelListLoading = false;
                emit channelListFailed(QStringLiteral("Disconnected from server."));
            }
            for (Buffer *b : std::as_const(m_bufferOrder))
                if (b->users())
                    b->users()->clear();
        }
        if (s == IrcConnection::State::Ready) {
            if (!m_notifyList.isEmpty())
                sendRaw(QStringLiteral("MONITOR + %1").arg(m_notifyList.join(u',')));
            for (const QString &channel : std::as_const(m_cfg.autojoin))
                join(channel);
        }
        emit connectionStateChanged();
    });
    connect(m_conn, &IrcConnection::tlsProtocolChanged, this, [this](const QString &proto) {
        if (m_tlsProtocol == proto)
            return;
        m_tlsProtocol = proto;
        emit connectionStateChanged();
    });
    connect(m_conn, &IrcConnection::saslAuthenticatedChanged, this, [this](bool ok) {
        if (m_saslAuthenticated == ok)
            return;
        m_saslAuthenticated = ok;
        emit connectionStateChanged();
    });
    connect(m_conn, &IrcConnection::nickChanged, this, [this](const QString &nick) {
        m_nick = nick;
        emit nickChanged();
    });
    connect(m_conn, &IrcConnection::localAddressChanged, this,
            [this](const QHostAddress &address) { m_localAddress = address; });
    connect(m_conn, &IrcConnection::capsChanged, this,
            [this](const QStringList &caps) { m_caps = caps; });
    connect(m_conn, &IrcConnection::errorOccurred, this, [this](const QString &err) {
        m_serverBuffer->appendLine(KindError, {}, err);
        emit networkError(err);
    });
    connect(m_conn, &IrcConnection::rawLineSent, this,
            [this](const QByteArray &l) { emit rawLine(true, l); });
    connect(m_conn, &IrcConnection::rawLineReceived, this,
            [this](const QByteArray &l) { emit rawLine(false, l); });

    m_thread.start();
}

Network::~Network()
{
    m_thread.quit();
    m_thread.wait(2000);
}

QString Network::name() const
{
    return m_cfg.name.isEmpty() ? m_cfg.connection.host : m_cfg.name;
}

void Network::connectToServer()
{
    emit _openRequested();
}

void Network::disconnectFromServer(const QString &quitMessage)
{
    emit _closeRequested(quitMessage);
}

void Network::sendNow(const IrcMessage &msg)
{
    emit _sendRequested(msg);
}

Buffer *Network::findBuffer(const QString &name) const
{
    if (m_isupport.same(name, m_serverBuffer->name()))
        return m_serverBuffer;
    return m_buffers.value(m_isupport.fold(name), nullptr);
}

Buffer *Network::bufferFor(const QString &name, Buffer::Type typeHint, bool create)
{
    const QString key = m_isupport.fold(name);
    if (Buffer *existing = m_buffers.value(key))
        return existing;
    if (!create)
        return nullptr;

    const Buffer::Type type = m_isupport.isChannel(name) ? Buffer::Type::Channel : typeHint;
    auto *buffer = new Buffer(type, name, this);
    if (buffer->users())
        buffer->users()->setIsupport(&m_isupport);
    m_buffers.insert(key, buffer);
    m_bufferOrder.append(buffer);
    emit bufferAdded(buffer);
    return buffer;
}

void Network::closeBuffer(Buffer *buffer)
{
    if (!buffer || buffer == m_serverBuffer)
        return;
    if (buffer->bufferType() == Buffer::Type::Channel && isConnected())
        part(buffer->name());
    removeBuffer(buffer->name());
}

void Network::removeBuffer(const QString &name)
{
    const QString key = m_isupport.fold(name);
    Buffer *buffer = m_buffers.take(key);
    if (!buffer)
        return;
    emit bufferAboutToBeRemoved(buffer);
    m_bufferOrder.removeAll(buffer);
    buffer->deleteLater();
}

QDateTime Network::serverTime(const IrcMessage &msg) const
{
    const QString t = msg.tag(QStringLiteral("time"));
    return t.isEmpty() ? QDateTime() : QDateTime::fromString(t, Qt::ISODateWithMs);
}

// ── Outgoing ────────────────────────────────────────────────────────────────

void Network::sendText(const QString &target, const QString &text, const QString &command,
                       bool asAction)
{
    // Leave headroom for "…:nick!user@host PRIVMSG target :" when the server
    // relays the line; 400 payload bytes is the conservative classic budget.
    constexpr qsizetype MaxPayload = 400;

    const QStringList inputLines = text.split(u'\n', Qt::SkipEmptyParts);
    for (const QString &inputLine : inputLines) {
        QByteArray remaining = inputLine.toUtf8();
        remaining.replace('\r', "").replace(QByteArray(1, '\0'), "");
        while (!remaining.isEmpty()) {
            const QByteArray piece = IrcMessage::truncateUtf8(remaining, MaxPayload);
            remaining.remove(0, piece.size());
            QString payload = QString::fromUtf8(piece);
            if (asAction)
                payload = ctcp::wrap(QStringLiteral("ACTION"), payload);

            IrcMessage msg;
            msg.command = command;
            msg.params = {target, payload};
            msg.forceTrailing = true;
            sendNow(msg);

            // Without echo-message the server won't reflect our line back.
            if (!m_caps.contains(QLatin1String("echo-message"))) {
                Buffer *buffer = bufferFor(target, Buffer::Type::Query);
                QString prefix;
                if (buffer->users())
                    prefix = buffer->users()->highestPrefix(m_nick);
                buffer->appendLine(asAction ? KindAction : KindSelf, m_nick,
                                   QString::fromUtf8(piece), prefix);
            }
        }
    }
}

void Network::sendMessage(const QString &target, const QString &text)
{
    sendText(target, text, QStringLiteral("PRIVMSG"), false);
}

void Network::sendAction(const QString &target, const QString &text)
{
    sendText(target, text, QStringLiteral("PRIVMSG"), true);
}

void Network::sendNotice(const QString &target, const QString &text)
{
    sendText(target, text, QStringLiteral("NOTICE"), false);
}

void Network::sendCtcp(const QString &target, const QString &command, const QString &args)
{
    IrcMessage msg;
    msg.command = QStringLiteral("PRIVMSG");
    msg.params = {target, ctcp::wrap(command, args)};
    msg.forceTrailing = true;
    sendNow(msg);
}

void Network::join(const QString &channel, const QString &key)
{
    IrcMessage msg;
    msg.command = QStringLiteral("JOIN");
    msg.params = {channel};
    if (!key.isEmpty())
        msg.params += key;
    sendNow(msg);
}

void Network::part(const QString &channel, const QString &reason)
{
    IrcMessage msg;
    msg.command = QStringLiteral("PART");
    msg.params = {channel};
    if (!reason.isEmpty())
        msg.params += reason;
    sendNow(msg);
}

void Network::setNick(const QString &nick)
{
    IrcMessage msg;
    msg.command = QStringLiteral("NICK");
    msg.params = {nick};
    sendNow(msg);
}

void Network::sendRaw(const QString &line)
{
    // Verbatim pass-through; the connection strips CR/LF/NUL before sending.
    if (!line.isEmpty())
        emit _sendRawRequested(line.toUtf8());
}

// ── Incoming ────────────────────────────────────────────────────────────────

void Network::handleMessage(const IrcMessage &msg)
{
    emit messageObserved(msg);
    // Run script event handlers first; /halt suppresses the default display.
    m_displaySuppressed = m_eventFilter ? m_eventFilter(msg) : false;

    const QString &cmd = msg.command;

    if (msg.isNumeric())
        handleNumeric(msg);
    else if (cmd == QLatin1String("PRIVMSG"))
        handlePrivmsg(msg, false);
    else if (cmd == QLatin1String("NOTICE"))
        handlePrivmsg(msg, true);
    else if (cmd == QLatin1String("JOIN"))
        handleJoin(msg);
    else if (cmd == QLatin1String("PART"))
        handlePart(msg);
    else if (cmd == QLatin1String("QUIT"))
        handleQuit(msg);
    else if (cmd == QLatin1String("KICK"))
        handleKick(msg);
    else if (cmd == QLatin1String("NICK"))
        handleNick(msg);
    else if (cmd == QLatin1String("MODE"))
        handleMode(msg);
    else if (cmd == QLatin1String("TOPIC"))
        handleTopicCmd(msg);
    else if (cmd == QLatin1String("AWAY")) {
        const bool away = !msg.params.isEmpty() && !msg.trailing().isEmpty();
        for (Buffer *b : std::as_const(m_bufferOrder))
            if (b->users())
                b->users()->setAway(msg.nick(), away);
    } else if (cmd == QLatin1String("CHGHOST")) {
        for (Buffer *b : std::as_const(m_bufferOrder))
            if (b->users())
                b->users()->setHostmask(msg.nick(), msg.param(0), msg.param(1));
    }
}

bool Network::addIgnore(const QString &mask)
{
    return m_ignore.add(mask);
}

bool Network::removeIgnore(const QString &mask)
{
    return m_ignore.remove(mask);
}

bool Network::addNotify(const QString &nick)
{
    for (const QString &n : std::as_const(m_notifyList))
        if (m_isupport.same(n, nick))
            return false;
    m_notifyList += nick;
    if (isConnected())
        sendRaw(QStringLiteral("MONITOR + %1").arg(nick));
    return true;
}

bool Network::removeNotify(const QString &nick)
{
    for (qsizetype i = 0; i < m_notifyList.size(); ++i) {
        if (m_isupport.same(m_notifyList.at(i), nick)) {
            m_notifyList.removeAt(i);
            if (isConnected())
                sendRaw(QStringLiteral("MONITOR - %1").arg(nick));
            return true;
        }
    }
    return false;
}

void Network::requestChannelList()
{
    if (!isConnected()) {
        emit channelListFailed(QStringLiteral("Connect to a network before listing channels."));
        return;
    }
    m_channelList.clear();
    m_channelListLoading = true;
    sendRaw(QStringLiteral("LIST"));
}

bool Network::isHighlight(const QString &text) const
{
    const QString folded = m_isupport.fold(text);
    if (folded.contains(m_isupport.fold(m_nick)))
        return true;
    for (const QString &word : m_highlightWords)
        if (!word.isEmpty() && folded.contains(m_isupport.fold(word)))
            return true;
    return false;
}

void Network::handlePrivmsg(const IrcMessage &msg, bool isNotice)
{
    if (msg.prefix.contains(u'!') && m_ignore.matches(msg.prefix))
        return; // silently dropped (mIRC /ignore semantics)

    // A script's on TEXT/ACTION handler called /halt: swallow the line entirely
    // (message display carries no state, so nothing else needs doing).
    if (m_displaySuppressed)
        return;

    const QString source = msg.nick();
    const QString target = msg.param(0);
    const QString text = msg.param(1);
    const bool fromSelf = m_isupport.same(source, m_nick);
    const bool fromServer = source.isEmpty() || !msg.prefix.contains(u'!');
    const QDateTime when = serverTime(msg);

    // Where does this line belong?
    Buffer *buffer = nullptr;
    if (m_isupport.isChannel(target))
        buffer = bufferFor(target, Buffer::Type::Channel);
    else if (fromServer)
        buffer = m_serverBuffer;
    else if (fromSelf) // echo-message reflection of our own query line
        buffer = bufferFor(target, Buffer::Type::Query);
    else
        buffer = bufferFor(source, Buffer::Type::Query);

    QString prefix;
    if (buffer->users())
        prefix = buffer->users()->highestPrefix(source);

    if (const auto request = ctcp::parse(text)) {
        if (request->command == QLatin1String("ACTION")) {
            buffer->appendLine(KindAction, source, request->params, prefix, when);
            if (!fromSelf && !fromServer
                && (buffer->bufferType() == Buffer::Type::Query
                    || isHighlight(request->params)))
                emit highlightReceived(buffer, source, request->params);
        } else if (!isNotice && !fromSelf) {
            handleCtcpRequest(source, *request);
        } else if (isNotice) {
            // CTCP reply (e.g. answer to our /ctcp version)
            buffer->appendLine(KindNotice, source,
                               QStringLiteral("CTCP %1 reply: %2")
                                   .arg(request->command, request->params),
                               prefix, when);
        }
        return;
    }

    const QString kind = fromSelf ? KindSelf : (isNotice ? KindNotice : KindMessage);
    buffer->appendLine(kind, source.isEmpty() ? msg.prefix : source, text, prefix, when);

    if (!fromSelf && !fromServer
        && (buffer->bufferType() == Buffer::Type::Query || isHighlight(text)))
        emit highlightReceived(buffer, source, text);
}

void Network::handleCtcpRequest(const QString &fromNick, const ctcp::Message &request)
{
    // DCC is never auto-answered: surface the offer and let the app confirm
    // with the user (security.md §3). It does not count against the CTCP
    // auto-reply budget since we send nothing back here.
    if (request.command == QLatin1String("DCC")) {
        if (const auto offer = dcc::parse(request.params)) {
            // Ignored users can't initiate transfers either.
            if (!m_ignore.matches(QStringLiteral("%1").arg(fromNick)))
                emit dccOffer(fromNick, fromNick, *offer);
        }
        return;
    }

    // Deliberately minimal and rate-limited; no OS, no version details, no
    // TIME (timezone leak) — security.md §3, §5.
    if (!m_ctcpLimiter.tryAcquire(QDateTime::currentMSecsSinceEpoch()))
        return;

    QString reply;
    if (request.command == QLatin1String("VERSION"))
        reply = QStringLiteral("ircade");
    else if (request.command == QLatin1String("PING"))
        reply = request.params.left(64);
    else if (request.command == QLatin1String("CLIENTINFO"))
        reply = QStringLiteral("ACTION CLIENTINFO PING VERSION");
    else
        return;

    IrcMessage msg;
    msg.command = QStringLiteral("NOTICE");
    msg.params = {fromNick, ctcp::wrap(request.command, reply)};
    sendNow(msg);
}

void Network::handleJoin(const IrcMessage &msg)
{
    const QString channel = msg.param(0);
    const QDateTime when = serverTime(msg);
    Buffer *buffer = bufferFor(channel, Buffer::Type::Channel);

    ChannelUser user;
    user.nick = msg.nick();
    user.user = msg.user();
    user.host = msg.host();
    // extended-join: JOIN <channel> <account> :<realname>
    if (msg.params.size() >= 2 && msg.param(1) != QLatin1String("*"))
        user.account = msg.param(1);
    if (buffer->users())
        buffer->users()->addUser(user);

    if (!m_displaySuppressed)
        buffer->appendLine(KindJoin, msg.nick(),
                           QStringLiteral("has joined %1").arg(channel), {}, when);
}

void Network::handlePart(const IrcMessage &msg)
{
    const QString channel = msg.param(0);
    Buffer *buffer = bufferFor(channel, Buffer::Type::Channel, false);
    if (!buffer)
        return;
    if (buffer->users())
        buffer->users()->removeUser(msg.nick());
    const QString reason = msg.params.size() > 1 ? msg.trailing() : QString();
    if (!m_displaySuppressed)
        buffer->appendLine(KindPart, msg.nick(),
                           reason.isEmpty()
                               ? QStringLiteral("has left %1").arg(channel)
                               : QStringLiteral("has left %1 (%2)").arg(channel, reason),
                           {}, serverTime(msg));
    if (m_isupport.same(msg.nick(), m_nick) && buffer->users())
        buffer->users()->clear();
}

void Network::handleQuit(const IrcMessage &msg)
{
    const QString reason = msg.trailing();
    const QDateTime when = serverTime(msg);
    for (Buffer *b : std::as_const(m_bufferOrder)) {
        if (b->users() && b->users()->contains(msg.nick())) {
            b->users()->removeUser(msg.nick());
            if (!m_displaySuppressed)
                b->appendLine(KindQuit, msg.nick(),
                              reason.isEmpty() ? QStringLiteral("has quit")
                                               : QStringLiteral("has quit (%1)").arg(reason),
                              {}, when);
        }
    }
}

void Network::handleKick(const IrcMessage &msg)
{
    const QString channel = msg.param(0);
    const QString victim = msg.param(1);
    Buffer *buffer = bufferFor(channel, Buffer::Type::Channel, false);
    if (!buffer)
        return;
    if (buffer->users())
        buffer->users()->removeUser(victim);
    const QString reason = msg.params.size() > 2 ? msg.trailing() : QString();
    if (!m_displaySuppressed)
        buffer->appendLine(KindKick, msg.nick(),
                           QStringLiteral("kicked %1%2").arg(
                               victim, reason.isEmpty()
                                           ? QString()
                                           : QStringLiteral(" (%1)").arg(reason)),
                           {}, serverTime(msg));
    if (m_isupport.same(victim, m_nick) && buffer->users())
        buffer->users()->clear();
}

void Network::handleNick(const IrcMessage &msg)
{
    const QString oldNick = msg.nick();
    const QString newNick = msg.param(0);
    const QDateTime when = serverTime(msg);

    for (Buffer *b : std::as_const(m_bufferOrder)) {
        if (b->users() && b->users()->contains(oldNick)) {
            b->users()->renameUser(oldNick, newNick);
            if (!m_displaySuppressed)
                b->appendLine(KindNick, oldNick,
                              QStringLiteral("is now known as %1").arg(newNick), {}, when);
        }
    }
    // A query with that person follows the rename.
    const QString key = m_isupport.fold(oldNick);
    if (Buffer *query = m_buffers.value(key); query && query->bufferType() == Buffer::Type::Query) {
        m_buffers.remove(key);
        m_buffers.insert(m_isupport.fold(newNick), query);
        query->rename(newNick);
        query->appendLine(KindNick, oldNick, QStringLiteral("is now known as %1").arg(newNick),
                          {}, when);
    }
}

void Network::handleMode(const IrcMessage &msg)
{
    const QString target = msg.param(0);
    if (!m_isupport.isChannel(target))
        return; // user modes: uninteresting for now

    Buffer *buffer = bufferFor(target, Buffer::Type::Channel, false);
    if (!buffer)
        return;

    const QList<ModeChange> changes = parseModeChanges(m_isupport, msg.params.mid(1));
    const QString listModes = m_isupport.chanModes().listModes;
    for (const ModeChange &change : changes) {
        if (change.isPrefix && buffer->users()) {
            buffer->users()->applyStatusMode(change.mode, change.set, change.arg);
        } else if (!change.isPrefix && !listModes.contains(change.mode)) {
            buffer->applyMode(change.mode, change.set);
        }
    }
    buffer->appendLine(KindMode, msg.nick(),
                       QStringLiteral("sets mode %1").arg(
                           QStringList(msg.params.mid(1)).join(u' ')),
                       {}, serverTime(msg));
}

void Network::handleTopicCmd(const IrcMessage &msg)
{
    Buffer *buffer = bufferFor(msg.param(0), Buffer::Type::Channel, false);
    if (!buffer)
        return;
    buffer->setTopic(msg.param(1));
    buffer->appendLine(KindTopic, msg.nick(),
                       QStringLiteral("changed the topic to: %1").arg(msg.param(1)), {},
                       serverTime(msg));
}

// mIRC-style readable WHOIS output into the server console.
bool Network::formatWhoisNumeric(const IrcMessage &msg)
{
    const QString &cmd = msg.command;
    const QString nick = msg.param(1);
    QString text;

    if (cmd == QLatin1String("301"))
        text = QStringLiteral("%1 is away: %2").arg(nick, msg.param(2));
    else if (cmd == QLatin1String("311"))
        text = QStringLiteral("%1 is %2@%3 (%4)")
                   .arg(nick, msg.param(2), msg.param(3), msg.param(5));
    else if (cmd == QLatin1String("312"))
        text = QStringLiteral("%1 is using server %2 (%3)").arg(nick, msg.param(2), msg.param(3));
    else if (cmd == QLatin1String("317"))
        text = QStringLiteral("%1 has been idle %2, signed on %3")
                   .arg(nick,
                        QStringLiteral("%1m %2s").arg(msg.param(2).toLongLong() / 60)
                            .arg(msg.param(2).toLongLong() % 60),
                        QDateTime::fromSecsSinceEpoch(msg.param(3).toLongLong())
                            .toString(QStringLiteral("yyyy-MM-dd hh:mm")));
    else if (cmd == QLatin1String("319"))
        text = QStringLiteral("%1 is on: %2").arg(nick, msg.param(2));
    else if (cmd == QLatin1String("330"))
        text = QStringLiteral("%1 is logged in as %2").arg(nick, msg.param(2));
    else if (cmd == QLatin1String("671"))
        text = QStringLiteral("%1 is using a secure connection").arg(nick);
    else if (cmd == QLatin1String("318"))
        text = QStringLiteral("End of WHOIS for %1").arg(nick);
    else
        return false;

    m_serverBuffer->appendLine(KindNotice, {}, text);
    return true;
}

void Network::handleNumeric(const IrcMessage &msg)
{
    const QString &cmd = msg.command;

    // MONITOR: online/offline notifications for the notify list.
    if (cmd == QLatin1String("730") || cmd == QLatin1String("731")) {
        const bool online = cmd == QLatin1String("730");
        const QStringList targets = msg.trailing().split(u',', Qt::SkipEmptyParts);
        for (const QString &target : targets) {
            const QString nick = target.section(u'!', 0, 0).trimmed();
            if (nick.isEmpty())
                continue;
            m_serverBuffer->appendLine(KindNotice, {},
                                       QStringLiteral("%1 is %2").arg(
                                           nick, online ? QStringLiteral("online")
                                                        : QStringLiteral("offline")));
            emit notifyChanged(nick, online);
        }
        return;
    }
    if (cmd == QLatin1String("734")) { // ERR_MONLISTFULL
        m_serverBuffer->appendLine(KindError, {},
                                   QStringLiteral("Notify list full on server: %1")
                                       .arg(msg.trailing()));
        return;
    }

    // LIST: accumulate silently, then announce once.
    if (cmd == QLatin1String("263") && msg.param(1).compare(QLatin1String("LIST"), Qt::CaseInsensitive) == 0) {
        m_channelListLoading = false;
        const QString reason = msg.trailing().isEmpty()
            ? QStringLiteral("Server rate-limited LIST — please wait and try again.")
            : msg.trailing();
        m_serverBuffer->appendLine(KindNotice, {}, reason);
        emit channelListFailed(reason);
        return;
    }
    if (cmd == QLatin1String("321"))
        return; // list header
    if (cmd == QLatin1String("322")) {
        if (m_channelList.size() < 50000) { // bound memory on huge networks (§6)
            m_channelList.append(QVariantMap{
                {QStringLiteral("name"), msg.param(1)},
                {QStringLiteral("users"), msg.param(2).toInt()},
                {QStringLiteral("topic"), msg.param(3)},
            });
            if (m_channelList.size() % 250 == 0)
                emit channelListProgress(int(m_channelList.size()));
        }
        return;
    }
    if (cmd == QLatin1String("323")) {
        m_channelListLoading = false;
        m_serverBuffer->appendLine(KindNotice, {},
                                   QStringLiteral("Channel list: %1 channels")
                                       .arg(m_channelList.size()));
        emit channelListReady(int(m_channelList.size()));
        return;
    }

    if (formatWhoisNumeric(msg))
        return;

    if (cmd == QLatin1String("001")) {
        m_isupport.clear();
        m_serverBuffer->appendLine(KindNotice, {}, msg.trailing());
    } else if (cmd == QLatin1String("005")) {
        // params: <nick> <token>... :are supported by this server
        QStringList tokens = msg.params.mid(1);
        if (!tokens.isEmpty())
            tokens.removeLast();
        m_isupport.applyTokens(tokens);
    } else if (cmd == QLatin1String("324")) { // RPL_CHANNELMODEIS
        if (Buffer *b = bufferFor(msg.param(1), Buffer::Type::Channel, false)) {
            const QList<ModeChange> changes = parseModeChanges(m_isupport, msg.params.mid(2));
            const QString listModes = m_isupport.chanModes().listModes;
            QString letters;
            for (const ModeChange &c : changes) {
                if (c.set && !c.isPrefix && !listModes.contains(c.mode))
                    letters += c.mode;
            }
            b->setModes(letters);
        }
    } else if (cmd == QLatin1String("332")) { // RPL_TOPIC
        if (Buffer *b = bufferFor(msg.param(1), Buffer::Type::Channel, false)) {
            b->setTopic(msg.param(2));
            b->appendLine(KindTopic, {}, QStringLiteral("Topic: %1").arg(msg.param(2)));
        }
    } else if (cmd == QLatin1String("333")) { // RPL_TOPICWHOTIME
        // skip: display detail, phase 2
    } else if (cmd == QLatin1String("353")) { // RPL_NAMREPLY
        const QString channel = msg.param(2);
        m_pendingNames[m_isupport.fold(channel)] += msg.param(3).split(u' ', Qt::SkipEmptyParts);
    } else if (cmd == QLatin1String("366")) { // RPL_ENDOFNAMES
        const QString channel = msg.param(1);
        const QStringList names = m_pendingNames.take(m_isupport.fold(channel));
        Buffer *buffer = bufferFor(channel, Buffer::Type::Channel, false);
        if (!buffer || !buffer->users())
            return;
        QList<ChannelUser> users;
        users.reserve(names.size());
        for (const QString &entry : names) {
            ChannelUser user;
            qsizetype i = 0;
            while (i < entry.size() && m_isupport.isPrefixChar(entry.at(i))) {
                user.modes += m_isupport.modeForPrefix(entry.at(i)); // multi-prefix
                ++i;
            }
            QString mask = entry.mid(i);
            const qsizetype bang = mask.indexOf(u'!'); // userhost-in-names
            if (bang >= 0) {
                user.nick = mask.left(bang);
                const qsizetype at = mask.indexOf(u'@', bang + 1);
                user.user = at < 0 ? mask.mid(bang + 1) : mask.mid(bang + 1, at - bang - 1);
                user.host = at < 0 ? QString() : mask.mid(at + 1);
            } else {
                user.nick = mask;
            }
            if (!user.nick.isEmpty())
                users.append(user);
        }
        buffer->users()->setUsers(users);
    } else if (cmd == QLatin1String("331")) { // RPL_NOTOPIC
        if (Buffer *b = bufferFor(msg.param(1), Buffer::Type::Channel, false))
            b->setTopic(QString());
    } else if (cmd == QLatin1String("432") || cmd == QLatin1String("433")) {
        m_serverBuffer->appendLine(KindError, {},
                                   QStringLiteral("%1: %2").arg(msg.param(1), msg.trailing()));
    } else {
        // Generic numerics (MOTD, LUSERS, ...) land in the server console.
        QStringList text = msg.params.mid(1); // params[0] is our nick
        m_serverBuffer->appendLine(KindNotice, {}, text.join(u' '), {}, serverTime(msg));
    }
}

} // namespace ircade
