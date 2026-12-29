#pragma once

#include "buffer.h"
#include "ctcp.h"
#include "dcc.h"
#include "ignorelist.h"
#include "ircconnection.h"
#include "isupport.h"

#include <QHash>
#include <QObject>
#include <QThread>

#include <functional>

namespace ircade {

// One IRC network session: owns the connection (on a worker thread), the
// server/channel/query buffers, ISUPPORT state and all protocol-event
// handling. Lives on the UI thread; talks to the connection only through
// queued signals (cross-cutting rule 3 in PLAN.md).
class Network : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString nick READ nick NOTIFY nickChanged)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectionStateChanged)
    Q_PROPERTY(int connectionState READ connectionStateInt NOTIFY connectionStateChanged)
    Q_PROPERTY(bool tls READ usesTls CONSTANT)
    Q_PROPERTY(QString tlsProtocol READ tlsProtocol NOTIFY connectionStateChanged)
    Q_PROPERTY(bool saslAuthenticated READ isSaslAuthenticated NOTIFY connectionStateChanged)

public:
    struct Config
    {
        QString name; // display name; falls back to host
        IrcConnection::Config connection;
        QStringList autojoin;
        QStringList ignoreMasks;
        QStringList notifyNicks; // watched via MONITOR
    };

    explicit Network(const Config &config, QObject *parent = nullptr);
    ~Network() override;

    QString name() const;
    QString nick() const { return m_nick; }
    bool isConnected() const { return m_connState == IrcConnection::State::Ready; }
    IrcConnection::State connectionState() const { return m_connState; }
    int connectionStateInt() const { return int(m_connState); }
    bool usesTls() const { return m_cfg.connection.tls; }
    QString tlsProtocol() const { return m_tlsProtocol; }
    bool isSaslAuthenticated() const { return m_saslAuthenticated; }
    const Isupport &isupport() const { return m_isupport; }

    Buffer *serverBuffer() const { return m_serverBuffer; }
    QList<Buffer *> buffers() const { return m_bufferOrder; }
    Buffer *findBuffer(const QString &name) const;
    Buffer *openQuery(const QString &nick) { return bufferFor(nick, Buffer::Type::Query); }
    // Part (if a joined channel) and drop the buffer. No-op for the server buffer.
    void closeBuffer(Buffer *buffer);

    // Ignore list (checked before any PRIVMSG/NOTICE is processed).
    IgnoreList &ignoreList() { return m_ignore; }
    bool addIgnore(const QString &mask);
    bool removeIgnore(const QString &mask);

    // Notify list (MONITOR). Changes are pushed to the server when connected.
    QStringList notifyList() const { return m_notifyList; }
    bool addNotify(const QString &nick);
    bool removeNotify(const QString &nick);

    // Words besides our own nick that trigger a highlight.
    QStringList highlightWords() const { return m_highlightWords; }
    void setHighlightWords(const QStringList &words) { m_highlightWords = words; }

    // The scripting layer installs an event filter here. It runs synchronously
    // for every handled message and returns true if a script called /halt(def),
    // in which case the *default display* of that message is suppressed while
    // state tracking (nick lists, topics, ...) still happens (mIRC semantics).
    using EventFilter = std::function<bool(const ircade::IrcMessage &)>;
    void setEventFilter(EventFilter filter) { m_eventFilter = std::move(filter); }

    // /list support: rows of {name, users, topic} once channelListReady fires.
    Q_INVOKABLE void requestChannelList();
    Q_INVOKABLE QVariantList channelList() const { return m_channelList; }

    // User actions. Outgoing text is split at safe UTF-8 boundaries so every
    // resulting PRIVMSG fits the 512-byte line budget.
    void connectToServer();
    void disconnectFromServer(const QString &quitMessage = {});
    void sendMessage(const QString &target, const QString &text);
    void sendAction(const QString &target, const QString &text);
    void sendNotice(const QString &target, const QString &text);
    void sendCtcp(const QString &target, const QString &command, const QString &args = {});
    void join(const QString &channel, const QString &key = {});
    void part(const QString &channel, const QString &reason = {});
    void setNick(const QString &nick);
    void sendRaw(const QString &line);

    // Best-effort local IP for DCC offers we originate (from the server socket;
    // may be a LAN address behind NAT — a manual override belongs in settings).
    QHostAddress localAddress() const { return m_localAddress; }

public slots:
    // Public so tests can inject protocol messages without a socket.
    void handleMessage(const ircade::IrcMessage &msg);

signals:
    void bufferAdded(ircade::Buffer *buffer);
    void bufferAboutToBeRemoved(ircade::Buffer *buffer);
    void highlightReceived(ircade::Buffer *buffer, const QString &nick, const QString &text);
    void notifyChanged(const QString &nick, bool online);
    void channelListProgress(int received);
    void channelListReady(int count);
    void channelListFailed(const QString &reason);
    // Every handled protocol message, for the scripting layer to map to events.
    void messageObserved(const ircade::IrcMessage &msg);
    // A "DCC ..." CTCP arrived; the app layer decides whether to accept.
    void dccOffer(const QString &peerPrefix, const QString &peerNick,
                  const ircade::dcc::Offer &offer);
    void connectionStateChanged();
    void nickChanged();
    void networkError(const QString &description);
    void rawLine(bool outgoing, const QByteArray &line);

    // Internal plumbing to the connection thread (queued).
    void _openRequested();
    void _closeRequested(const QString &quitMessage);
    void _sendRequested(const ircade::IrcMessage &message);
    void _sendRawRequested(const QByteArray &line);

private:
    Buffer *bufferFor(const QString &name, Buffer::Type typeHint, bool create = true);
    void removeBuffer(const QString &name);
    void sendText(const QString &target, const QString &text, const QString &command,
                  bool asAction);
    void sendNow(const IrcMessage &msg);
    QDateTime serverTime(const IrcMessage &msg) const;

    bool isHighlight(const QString &text) const;
    bool formatWhoisNumeric(const IrcMessage &msg); // true if handled
    void handlePrivmsg(const IrcMessage &msg, bool isNotice);
    void handleCtcpRequest(const QString &fromNick, const ctcp::Message &request);
    void handleJoin(const IrcMessage &msg);
    void handlePart(const IrcMessage &msg);
    void handleQuit(const IrcMessage &msg);
    void handleKick(const IrcMessage &msg);
    void handleNick(const IrcMessage &msg);
    void handleMode(const IrcMessage &msg);
    void handleTopicCmd(const IrcMessage &msg);
    void handleNumeric(const IrcMessage &msg);

    Config m_cfg;
    QThread m_thread;
    IrcConnection *m_conn = nullptr;
    IrcConnection::State m_connState = IrcConnection::State::Disconnected;

    Isupport m_isupport;
    QString m_nick;
    QString m_tlsProtocol;
    bool m_saslAuthenticated = false;
    QHostAddress m_localAddress;
    QStringList m_caps;

    Buffer *m_serverBuffer = nullptr;
    QHash<QString, Buffer *> m_buffers; // key: case-folded name
    QList<Buffer *> m_bufferOrder;
    QHash<QString, QStringList> m_pendingNames; // NAMES accumulation per channel

    ctcp::ReplyLimiter m_ctcpLimiter;
    EventFilter m_eventFilter;
    bool m_displaySuppressed = false; // set per-message by the event filter
    IgnoreList m_ignore;
    QStringList m_notifyList;
    QStringList m_highlightWords;
    QVariantList m_channelList;
    bool m_channelListLoading = false;
};

} // namespace ircade
