#pragma once

#include "ircmessage.h"

#include <QObject>
#include <QQueue>
#include <QSslSocket>
#include <QStringList>
#include <QTimer>

namespace ircade {

// One socket to one IRC server: TLS, line framing, registration, CAP
// negotiation, SASL, PING liveness, send throttling and reconnect backoff.
// Thread-agnostic; Network moves it to a worker thread and talks to it only
// through queued signals/slots.
//
// Security posture (security.md §1, §2, §4, §6):
//  - TLS with full verification by default; a SHA-256 pin may whitelist one
//    known cert (TOFU), otherwise verification errors abort the connection.
//  - Plaintext requires an explicit opt-in and refuses to carry SASL PLAIN.
//  - Incoming lines are length-capped before parsing; oversized garbage
//    drops the connection instead of growing buffers.
//  - Outgoing traffic is token-bucket throttled.
class IrcConnection : public QObject
{
    Q_OBJECT

public:
    struct Config
    {
        QString host;
        quint16 port = 6697;
        bool tls = true;               // false requires explicit user opt-in upstream
        QByteArray pinnedCertSha256;   // hex/raw SHA-256 of the peer cert (optional)

        QString serverPassword;        // PASS
        QString nick;
        QString altNick;
        QString user = QStringLiteral("ircade");
        QString realName = QStringLiteral("ircade user"); // generic by default (§5)

        QString saslUser;
        QString saslPassword;
        bool saslExternal = false;     // CertFP via TLS client cert (set socket cert upstream)
        bool abortOnSaslFail = true;   // never silently continue unauthenticated (§4)

        QStringList wantedCaps = defaultCaps();
        bool autoReconnect = true;

        // SOCKS5 proxy (e.g. Tor). Qt passes the hostname to the proxy, so
        // DNS resolves remotely — no local DNS leak (security.md §5).
        QString proxyHost;
        quint16 proxyPort = 0;
        QString proxyUser;
        QString proxyPassword;
    };

    enum class State { Disconnected, Connecting, Registering, Ready };
    Q_ENUM(State)

    explicit IrcConnection(const Config &config, QObject *parent = nullptr);

    State state() const { return m_state; }
    QString nick() const { return m_nick; }
    QHostAddress localAddress() const { return m_localAddress; }
    QStringList enabledCaps() const { return m_enabledCaps; }
    bool capEnabled(const QString &cap) const { return m_enabledCaps.contains(cap); }

    static QStringList defaultCaps();

    // Largest buffered partial line before we assume garbage and disconnect.
    static constexpr qsizetype MaxLineBytes = IrcMessage::MaxTagBytes + IrcMessage::MaxBodyBytes;
    static constexpr qsizetype MaxReadBuffer = MaxLineBytes * 4;

public slots:
    void open();
    void close(const QString &quitMessage = QString()); // user-requested: no reconnect
    void send(const ircade::IrcMessage &message);
    void sendRaw(const QByteArray &line); // one line, no CRLF; caller-built commands

signals:
    void stateChanged(ircade::IrcConnection::State state);
    void messageReceived(const ircade::IrcMessage &message);
    void rawLineSent(const QByteArray &line);
    void rawLineReceived(const QByteArray &line);
    void capsChanged(const QStringList &enabled);
    void nickChanged(const QString &nick);
    void localAddressChanged(const QHostAddress &address);
    void tlsProtocolChanged(const QString &protocol);
    void saslAuthenticatedChanged(bool authenticated);
    void errorOccurred(const QString &description);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSslErrors(const QList<QSslError> &errors);
    void onThrottleTick();
    void onLivenessCheck();
    void onReconnectDue();

private:
    void setState(State s);
    void beginRegistration();
    void handleLine(const QByteArray &line);
    void handleCap(const IrcMessage &msg);
    void handleAuthenticate(const IrcMessage &msg);
    void startSasl();
    void finishCapNegotiation();
    void tryNextNick();
    void enqueue(const QByteArray &line, bool prioritized = false);
    void writeLine(const QByteArray &line);
    void refillTokens();
    void scheduleReconnect();
    void teardownSocket();

    Config m_cfg;
    QSslSocket *m_socket = nullptr;
    State m_state = State::Disconnected;
    QByteArray m_readBuffer;

    QString m_nick;
    QHostAddress m_localAddress;
    int m_nickAttempt = 0;

    // CAP / SASL negotiation state
    QStringList m_offeredCaps;
    QStringList m_enabledCaps;
    int m_pendingCapReqs = 0;
    bool m_capDone = false;
    bool m_saslInFlight = false;

    // Token-bucket send throttle: burst of 4, then one line per 2 s.
    QQueue<QByteArray> m_sendQueue;
    double m_tokens = 4.0;
    qint64 m_lastRefillMs = 0;
    QTimer *m_throttleTimer = nullptr;

    QTimer *m_livenessTimer = nullptr;
    qint64 m_lastActivityMs = 0;
    bool m_pingSent = false;

    QTimer *m_reconnectTimer = nullptr;
    int m_reconnectAttempt = 0;
    bool m_userClosed = false;
};

} // namespace ircade
