#pragma once

#include "dcc.h"

#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

namespace ircade {

// A DCC CHAT session: a direct line-based conversation with one peer, outside
// any server. Constructed only after the user accepts an offer. Lines are
// framed on newlines and capped so a peer can't grow memory without bound
// (security.md §2, §6).
class DccChat : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString peer READ peer CONSTANT)
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)

public:
    static constexpr qsizetype MaxLineBytes = 8192;
    static constexpr qsizetype MaxBuffer = MaxLineBytes * 4;

    // Incoming: connect out to a peer who offered us a chat.
    static DccChat *connectTo(const QString &peer, const dcc::Offer &offer,
                              QObject *parent = nullptr);

    // Outgoing: listen on a port in [portLow, portHigh] for the peer to connect.
    // listenPort() is valid immediately so the caller can send the CHAT offer.
    static DccChat *listenFor(const QString &peer, quint16 portLow, quint16 portHigh,
                              QObject *parent = nullptr);

    QString peer() const { return m_peer; }
    quint16 listenPort() const { return m_listenPort; }
    bool isConnected() const { return m_socket && m_socket->state() == QTcpSocket::ConnectedState; }

    Q_INVOKABLE void send(const QString &text);
    Q_INVOKABLE void close();

signals:
    void lineReceived(const QString &text);
    void connectedChanged();
    void errorOccurred(const QString &description);

private:
    explicit DccChat(QObject *parent);
    void onReadyRead();

    void bindSocket(QTcpSocket *socket);

    QString m_peer;
    QTcpSocket *m_socket = nullptr;
    QTcpServer *m_server = nullptr;
    quint16 m_listenPort = 0;
    QByteArray m_buffer;
};

} // namespace ircade
