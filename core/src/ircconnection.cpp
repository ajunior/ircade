#include "ircconnection.h"

#include "sasl.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QSslCertificate>

namespace ircade {

namespace {
constexpr double TokenBurst = 4.0;
constexpr double TokensPerSecond = 0.5;
constexpr int ThrottleTickMs = 250;
constexpr int LivenessTickMs = 30000;
constexpr int PingAfterIdleMs = 90000;
constexpr int DeadAfterIdleMs = 240000;
constexpr int MaxReconnectDelayS = 300;
} // namespace

QStringList IrcConnection::defaultCaps()
{
    return {
        QStringLiteral("message-tags"),   QStringLiteral("server-time"),
        QStringLiteral("account-tag"),    QStringLiteral("away-notify"),
        QStringLiteral("multi-prefix"),   QStringLiteral("userhost-in-names"),
        QStringLiteral("echo-message"),   QStringLiteral("extended-join"),
        QStringLiteral("chghost"),        QStringLiteral("cap-notify"),
        QStringLiteral("batch"),
    };
}

IrcConnection::IrcConnection(const Config &config, QObject *parent)
    : QObject(parent), m_cfg(config), m_nick(config.nick)
{
    qRegisterMetaType<IrcMessage>();
    qRegisterMetaType<State>("ircade::IrcConnection::State");

    m_throttleTimer = new QTimer(this);
    m_throttleTimer->setInterval(ThrottleTickMs);
    connect(m_throttleTimer, &QTimer::timeout, this, &IrcConnection::onThrottleTick);

    m_livenessTimer = new QTimer(this);
    m_livenessTimer->setInterval(LivenessTickMs);
    connect(m_livenessTimer, &QTimer::timeout, this, &IrcConnection::onLivenessCheck);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &IrcConnection::onReconnectDue);
}

void IrcConnection::setState(State s)
{
    if (m_state == s)
        return;
    m_state = s;
    emit stateChanged(s);
}

void IrcConnection::open()
{
    if (m_socket)
        return; // already connecting/connected

    m_userClosed = false;
    m_readBuffer.clear();
    m_sendQueue.clear();
    m_tokens = TokenBurst;
    m_lastRefillMs = QDateTime::currentMSecsSinceEpoch();
    m_offeredCaps.clear();
    m_enabledCaps.clear();
    m_pendingCapReqs = 0;
    m_capDone = false;
    m_saslInFlight = false;
    m_nickAttempt = 0;
    m_nick = m_cfg.nick;
    m_pingSent = false;
    emit tlsProtocolChanged({});
    emit saslAuthenticatedChanged(false);

    m_socket = new QSslSocket(this);
    if (!m_cfg.proxyHost.isEmpty()) {
        QNetworkProxy proxy(QNetworkProxy::Socks5Proxy, m_cfg.proxyHost, m_cfg.proxyPort,
                            m_cfg.proxyUser, m_cfg.proxyPassword);
        m_socket->setProxy(proxy);
    }
    connect(m_socket, &QSslSocket::readyRead, this, &IrcConnection::onReadyRead);
    connect(m_socket, &QSslSocket::disconnected, this, &IrcConnection::onDisconnected);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &IrcConnection::onSocketError);

    setState(State::Connecting);
    if (m_cfg.tls) {
        connect(m_socket, &QSslSocket::sslErrors, this, &IrcConnection::onSslErrors);
        connect(m_socket, &QSslSocket::encrypted, this, &IrcConnection::onConnected);
        m_socket->connectToHostEncrypted(m_cfg.host, m_cfg.port);
    } else {
        connect(m_socket, &QSslSocket::connected, this, &IrcConnection::onConnected);
        m_socket->connectToHost(m_cfg.host, m_cfg.port);
    }
}

void IrcConnection::close(const QString &quitMessage)
{
    m_userClosed = true;
    m_reconnectTimer->stop();
    if (!m_socket) {
        setState(State::Disconnected);
        return;
    }
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        IrcMessage quit;
        quit.command = QStringLiteral("QUIT");
        quit.params = {quitMessage.isEmpty() ? QStringLiteral("ircade") : quitMessage};
        writeLine(quit.serialized().chopped(2));
        m_socket->flush();
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->waitForDisconnected(1000);
    } else {
        m_socket->abort();
        onDisconnected();
    }
}

void IrcConnection::onSslErrors(const QList<QSslError> &errors)
{
    // A pinned certificate may whitelist exactly one known peer (TOFU flow,
    // security.md §1). Anything else: hard failure, no interactive override here.
    if (!m_cfg.pinnedCertSha256.isEmpty()) {
        const QSslCertificate peer = m_socket->peerCertificate();
        if (!peer.isNull()) {
            const QByteArray digest =
                QCryptographicHash::hash(peer.toDer(), QCryptographicHash::Sha256);
            QByteArray pin = m_cfg.pinnedCertSha256;
            if (pin.size() == 64) // accept hex form
                pin = QByteArray::fromHex(pin);
            if (digest == pin) {
                m_socket->ignoreSslErrors(errors);
                return;
            }
        }
    }
    QStringList texts;
    for (const QSslError &e : errors)
        texts += e.errorString();
    emit errorOccurred(QStringLiteral("TLS verification failed: %1").arg(texts.join(u"; ")));
    // errorOccurred + disconnect follow from the socket teardown
    m_socket->abort();
}

void IrcConnection::onConnected()
{
    m_lastActivityMs = QDateTime::currentMSecsSinceEpoch();
    m_localAddress = m_socket->localAddress(); // for DCC offers we originate
    emit localAddressChanged(m_localAddress);
    if (m_cfg.tls) {
        QString proto = QStringLiteral("TLS");
        switch (m_socket->sessionProtocol()) {
        case QSsl::TlsV1_3:
        case QSsl::TlsV1_3OrLater:
            proto = QStringLiteral("TLS 1.3");
            break;
        case QSsl::TlsV1_2:
        case QSsl::TlsV1_2OrLater:
            proto = QStringLiteral("TLS 1.2");
            break;
        default:
            break;
        }
        emit tlsProtocolChanged(proto);
    }
    m_livenessTimer->start();
    beginRegistration();
}

void IrcConnection::beginRegistration()
{
    setState(State::Registering);
    enqueue(QByteArrayLiteral("CAP LS 302"), true);
    if (!m_cfg.serverPassword.isEmpty()) {
        IrcMessage pass;
        pass.command = QStringLiteral("PASS");
        pass.params = {m_cfg.serverPassword};
        enqueue(pass.serialized().chopped(2), true);
    }
    IrcMessage nick;
    nick.command = QStringLiteral("NICK");
    nick.params = {m_nick};
    enqueue(nick.serialized().chopped(2), true);
    IrcMessage user;
    user.command = QStringLiteral("USER");
    user.params = {m_cfg.user, QStringLiteral("0"), QStringLiteral("*"), m_cfg.realName};
    enqueue(user.serialized().chopped(2), true);
}

void IrcConnection::onReadyRead()
{
    m_lastActivityMs = QDateTime::currentMSecsSinceEpoch();
    m_pingSent = false;
    m_readBuffer += m_socket->readAll();

    if (m_readBuffer.size() > MaxReadBuffer) {
        emit errorOccurred(QStringLiteral("Protocol error: oversized line from server"));
        m_socket->abort();
        return;
    }

    qsizetype start = 0;
    while (true) {
        const qsizetype nl = m_readBuffer.indexOf('\n', start);
        if (nl < 0)
            break;
        QByteArray line = m_readBuffer.mid(start, nl - start);
        if (line.endsWith('\r'))
            line.chop(1);
        start = nl + 1;
        if (line.isEmpty())
            continue;
        if (line.size() > MaxLineBytes)
            line.truncate(MaxLineBytes); // never buffer/parse unbounded input
        handleLine(line);
        if (!m_socket) // handleLine may have torn the connection down
            return;
    }
    m_readBuffer.remove(0, start);
}

void IrcConnection::handleLine(const QByteArray &line)
{
    emit rawLineReceived(line);
    const IrcMessage msg = IrcMessage::parse(line);
    if (!msg.isValid())
        return;

    const QString &cmd = msg.command;

    if (cmd == QLatin1String("PING")) {
        IrcMessage pong;
        pong.command = QStringLiteral("PONG");
        pong.params = msg.params;
        enqueue(pong.serialized().chopped(2), true);
        return;
    }
    if (cmd == QLatin1String("CAP")) {
        handleCap(msg);
        emit messageReceived(msg);
        return;
    }
    if (cmd == QLatin1String("AUTHENTICATE")) {
        handleAuthenticate(msg);
        return;
    }
    if (cmd == QLatin1String("ERROR")) {
        emit errorOccurred(QStringLiteral("Server error: %1").arg(msg.trailing()));
        emit messageReceived(msg);
        return;
    }

    if (m_state == State::Registering) {
        if (cmd == QLatin1String("001")) {
            m_nick = msg.param(0).isEmpty() ? m_nick : msg.param(0);
            emit nickChanged(m_nick);
            m_reconnectAttempt = 0;
            setState(State::Ready);
        } else if (cmd == QLatin1String("433") || cmd == QLatin1String("436")) {
            tryNextNick();
        } else if (cmd == QLatin1String("903")) {
            m_saslInFlight = false;
            emit saslAuthenticatedChanged(true);
            finishCapNegotiation();
        } else if (cmd == QLatin1String("902") || cmd == QLatin1String("904")
                   || cmd == QLatin1String("905") || cmd == QLatin1String("906")
                   || cmd == QLatin1String("907")) {
            m_saslInFlight = false;
            emit errorOccurred(QStringLiteral("SASL authentication failed (%1)").arg(cmd));
            if (m_cfg.abortOnSaslFail) {
                m_userClosed = true; // don't retry a bad password in a loop
                m_socket->abort();
                return;
            }
            finishCapNegotiation();
        }
    } else if (cmd == QLatin1String("NICK") && msg.nick() == m_nick) {
        m_nick = msg.param(0);
        emit nickChanged(m_nick);
    }

    emit messageReceived(msg);
}

void IrcConnection::tryNextNick()
{
    ++m_nickAttempt;
    if (m_nickAttempt == 1 && !m_cfg.altNick.isEmpty() && m_cfg.altNick != m_cfg.nick)
        m_nick = m_cfg.altNick;
    else if (m_nickAttempt < 8)
        m_nick = m_cfg.nick + QString(m_nickAttempt, u'_');
    else {
        emit errorOccurred(QStringLiteral("No available nickname"));
        m_socket->abort();
        return;
    }
    IrcMessage nick;
    nick.command = QStringLiteral("NICK");
    nick.params = {m_nick};
    enqueue(nick.serialized().chopped(2), true);
}

void IrcConnection::handleCap(const IrcMessage &msg)
{
    const QString sub = msg.param(1).toUpper();

    if (sub == QLatin1String("LS") || sub == QLatin1String("NEW")) {
        const bool continued = msg.param(2) == QLatin1String("*");
        const QString capsStr = continued ? msg.param(3) : msg.param(2);
        const QStringList caps = capsStr.split(u' ', Qt::SkipEmptyParts);
        for (const QString &cap : caps) {
            const QString name = cap.section(u'=', 0, 0);
            if (!m_offeredCaps.contains(name))
                m_offeredCaps += name;
        }
        if (sub == QLatin1String("LS") && continued)
            return; // more LS lines coming

        QStringList want;
        for (const QString &cap : m_cfg.wantedCaps)
            if (m_offeredCaps.contains(cap) && !m_enabledCaps.contains(cap))
                want += cap;
        const bool saslUsable = m_offeredCaps.contains(QLatin1String("sasl"))
            && (m_cfg.saslExternal || (!m_cfg.saslUser.isEmpty() && m_cfg.tls));
        if (saslUsable && !m_enabledCaps.contains(QLatin1String("sasl")))
            want += QStringLiteral("sasl");

        if (want.isEmpty()) {
            if (sub == QLatin1String("LS"))
                finishCapNegotiation();
            return;
        }
        IrcMessage req;
        req.command = QStringLiteral("CAP");
        req.params = {QStringLiteral("REQ"), want.join(u' ')};
        ++m_pendingCapReqs;
        enqueue(req.serialized().chopped(2), true);
    } else if (sub == QLatin1String("ACK") || sub == QLatin1String("NAK")) {
        const QStringList caps = msg.trailing().split(u' ', Qt::SkipEmptyParts);
        if (sub == QLatin1String("ACK")) {
            for (const QString &cap : caps) {
                if (cap.startsWith(u'-'))
                    m_enabledCaps.removeAll(cap.mid(1));
                else if (!m_enabledCaps.contains(cap))
                    m_enabledCaps += cap;
            }
            emit capsChanged(m_enabledCaps);
        }
        if (m_pendingCapReqs > 0)
            --m_pendingCapReqs;
        if (m_pendingCapReqs == 0 && !m_capDone) {
            if (m_enabledCaps.contains(QLatin1String("sasl")) && sub == QLatin1String("ACK"))
                startSasl();
            else
                finishCapNegotiation();
        }
    } else if (sub == QLatin1String("DEL")) {
        const QStringList caps = msg.param(2).split(u' ', Qt::SkipEmptyParts);
        for (const QString &cap : caps) {
            m_offeredCaps.removeAll(cap);
            m_enabledCaps.removeAll(cap);
        }
        emit capsChanged(m_enabledCaps);
    }
}

void IrcConnection::startSasl()
{
    // SASL PLAIN over cleartext would hand out the password (security.md §4).
    if (!m_cfg.saslExternal && !m_cfg.tls) {
        emit errorOccurred(QStringLiteral("Refusing SASL PLAIN without TLS"));
        finishCapNegotiation();
        return;
    }
    m_saslInFlight = true;
    enqueue(m_cfg.saslExternal ? QByteArrayLiteral("AUTHENTICATE EXTERNAL")
                               : QByteArrayLiteral("AUTHENTICATE PLAIN"),
            true);
}

void IrcConnection::handleAuthenticate(const IrcMessage &msg)
{
    if (!m_saslInFlight || msg.param(0) != QLatin1String("+"))
        return;
    QByteArray b64;
    if (!m_cfg.saslExternal) {
        b64 = sasl::plainPayload(m_cfg.saslUser, m_cfg.saslPassword).toBase64();
    }
    const QList<QByteArray> parts = sasl::chunks(b64);
    for (const QByteArray &part : parts)
        enqueue(QByteArrayLiteral("AUTHENTICATE ") + part, true);
}

void IrcConnection::finishCapNegotiation()
{
    if (m_capDone || m_state != State::Registering)
        return;
    m_capDone = true;
    enqueue(QByteArrayLiteral("CAP END"), true);
}

void IrcConnection::send(const IrcMessage &message)
{
    enqueue(message.serialized().chopped(2));
}

void IrcConnection::sendRaw(const QByteArray &line)
{
    // Same anti-injection guarantee as IrcMessage::serialized().
    QByteArray clean = line;
    clean.replace('\r', "").replace('\n', "").replace(QByteArray(1, '\0'), "");
    enqueue(IrcMessage::truncateUtf8(clean, MaxLineBytes));
}

void IrcConnection::enqueue(const QByteArray &line, bool prioritized)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    if (prioritized) { // liveness + registration traffic skips the bucket
        writeLine(line);
        return;
    }
    refillTokens();
    if (m_sendQueue.isEmpty() && m_tokens >= 1.0) {
        m_tokens -= 1.0;
        writeLine(line);
        return;
    }
    m_sendQueue.enqueue(line);
    if (!m_throttleTimer->isActive())
        m_throttleTimer->start();
}

void IrcConnection::refillTokens()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    m_tokens = qMin(TokenBurst, m_tokens + (now - m_lastRefillMs) / 1000.0 * TokensPerSecond);
    m_lastRefillMs = now;
}

void IrcConnection::onThrottleTick()
{
    refillTokens();
    while (!m_sendQueue.isEmpty() && m_tokens >= 1.0) {
        m_tokens -= 1.0;
        writeLine(m_sendQueue.dequeue());
    }
    if (m_sendQueue.isEmpty())
        m_throttleTimer->stop();
}

void IrcConnection::writeLine(const QByteArray &line)
{
    if (!m_socket)
        return;
    m_socket->write(line + "\r\n");
    emit rawLineSent(line);
}

void IrcConnection::onLivenessCheck()
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    const qint64 idle = QDateTime::currentMSecsSinceEpoch() - m_lastActivityMs;
    if (idle > DeadAfterIdleMs) {
        emit errorOccurred(QStringLiteral("Connection timed out"));
        m_socket->abort();
    } else if (idle > PingAfterIdleMs && !m_pingSent) {
        m_pingSent = true;
        enqueue(QByteArrayLiteral("PING :ircade"), true);
    }
}

void IrcConnection::onSocketError(QAbstractSocket::SocketError)
{
    if (m_socket)
        emit errorOccurred(m_socket->errorString());
    onDisconnected();
}

void IrcConnection::onDisconnected()
{
    teardownSocket();
    setState(State::Disconnected);
    if (!m_userClosed && m_cfg.autoReconnect)
        scheduleReconnect();
}

void IrcConnection::teardownSocket()
{
    m_livenessTimer->stop();
    m_throttleTimer->stop();
    m_sendQueue.clear();
    m_readBuffer.clear();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

void IrcConnection::scheduleReconnect()
{
    if (m_reconnectTimer->isActive())
        return;
    // Exponential backoff with ±25% jitter (security.md §6).
    const int base = qMin(MaxReconnectDelayS, 2 << qMin(m_reconnectAttempt, 8));
    const double jitter = 0.75 + QRandomGenerator::global()->generateDouble() * 0.5;
    ++m_reconnectAttempt;
    m_reconnectTimer->start(int(base * jitter * 1000));
}

void IrcConnection::onReconnectDue()
{
    if (!m_userClosed && !m_socket)
        open();
}

} // namespace ircade
