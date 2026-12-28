#include "dccchat.h"

#include "textutil.h"

namespace ircade {

DccChat::DccChat(QObject *parent) : QObject(parent) {}

void DccChat::bindSocket(QTcpSocket *socket)
{
    m_socket = socket;
    connect(m_socket, &QTcpSocket::readyRead, this, &DccChat::onReadyRead);
    connect(m_socket, &QTcpSocket::connected, this, &DccChat::connectedChanged);
    connect(m_socket, &QTcpSocket::disconnected, this, &DccChat::connectedChanged);
    connect(m_socket, &QTcpSocket::errorOccurred, this,
            [this] { emit errorOccurred(m_socket->errorString()); });
}

DccChat *DccChat::connectTo(const QString &peer, const dcc::Offer &offer, QObject *parent)
{
    auto *chat = new DccChat(parent);
    chat->m_peer = peer;
    chat->bindSocket(new QTcpSocket(chat));
    chat->m_socket->connectToHost(offer.address, offer.port);
    return chat;
}

DccChat *DccChat::listenFor(const QString &peer, quint16 portLow, quint16 portHigh,
                            QObject *parent)
{
    auto *chat = new DccChat(parent);
    chat->m_peer = peer;
    chat->m_server = new QTcpServer(chat);
    bool bound = false;
    for (quint16 port = portLow; port <= portHigh && port != 0; ++port) {
        if (chat->m_server->listen(QHostAddress::Any, port)) {
            bound = true;
            break;
        }
    }
    if (!bound) {
        delete chat;
        return nullptr;
    }
    chat->m_listenPort = chat->m_server->serverPort();
    connect(chat->m_server, &QTcpServer::newConnection, chat, [chat] {
        if (chat->m_socket) {
            if (QTcpSocket *extra = chat->m_server->nextPendingConnection())
                extra->abort();
            return;
        }
        chat->bindSocket(chat->m_server->nextPendingConnection());
        chat->m_server->close();
        emit chat->connectedChanged();
    });
    return chat;
}

void DccChat::onReadyRead()
{
    m_buffer += m_socket->readAll();
    if (m_buffer.size() > MaxBuffer) {
        emit errorOccurred(QStringLiteral("Peer sent an oversized line; closing"));
        m_socket->abort();
        m_buffer.clear();
        return;
    }
    qsizetype nl;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        QByteArray line = m_buffer.left(nl);
        if (line.endsWith('\r'))
            line.chop(1);
        m_buffer.remove(0, nl + 1);
        // Strip control codes/escape sequences before the line reaches the UI.
        emit lineReceived(stripFormatting(QString::fromUtf8(line)));
    }
}

void DccChat::send(const QString &text)
{
    if (!isConnected())
        return;
    QByteArray line = text.toUtf8();
    line.replace('\r', "").replace('\n', "").replace(QByteArray(1, '\0'), "");
    m_socket->write(line + "\n");
}

void DccChat::close()
{
    if (m_socket)
        m_socket->disconnectFromHost();
}

} // namespace ircade
