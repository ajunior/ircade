#include "dcctransfer.h"

#include <QFileInfo>
#include <QTimer>
#include <QtEndian>

namespace ircade {

DccTransfer::DccTransfer(QObject *parent) : QObject(parent) {}

DccTransfer *DccTransfer::incomingFrom(const QString &peer, const dcc::Offer &offer,
                                       const QString &savePath, quint64 resumeFrom,
                                       QObject *parent)
{
    auto *t = new DccTransfer(parent);
    t->m_incoming = true;
    t->m_peer = peer;
    t->m_fileName = dcc::sanitizeFileName(offer.argument); // defence in depth
    t->m_savePath = savePath;
    t->m_address = offer.address;
    t->m_port = offer.port;
    t->m_fileSize = offer.fileSize;
    t->m_resumeFrom = resumeFrom;
    t->m_transferred = resumeFrom;
    return t;
}

DccTransfer *DccTransfer::outgoingFile(const QString &peer, const QString &filePath,
                                       quint16 portLow, quint16 portHigh, QObject *parent)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile())
        return nullptr;

    auto *t = new DccTransfer(parent);
    t->m_incoming = false;
    t->m_peer = peer;
    t->m_fileName = info.fileName();
    t->m_savePath = filePath; // source path for outgoing
    t->m_fileSize = quint64(info.size());
    t->m_file.setFileName(filePath);

    t->m_server = new QTcpServer(t);
    bool bound = false;
    for (quint16 port = portLow; port <= portHigh && port != 0; ++port) {
        if (t->m_server->listen(QHostAddress::Any, port)) {
            bound = true;
            break;
        }
    }
    if (!bound) {
        delete t;
        return nullptr;
    }
    t->m_listenPort = t->m_server->serverPort();
    connect(t->m_server, &QTcpServer::newConnection, t, &DccTransfer::onPeerConnected);
    return t;
}

double DccTransfer::rate() const
{
    const qint64 ms = m_clock.isValid() ? m_clock.elapsed() : 0;
    if (ms <= 0)
        return 0.0;
    return double(qint64(m_transferred) - m_startBytes) * 1000.0 / double(ms);
}

void DccTransfer::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    emit stateChanged();
}

void DccTransfer::fail(const QString &reason)
{
    m_error = reason;
    if (m_file.isOpen())
        m_file.close();
    if (m_socket)
        m_socket->abort();
    setState(State::Failed);
}

void DccTransfer::start()
{
    if (m_state != State::Pending)
        return;

    if (!m_incoming) {
        // Outgoing: the listener is already up; open the source file and wait
        // for the receiver to connect. Give up if nobody does.
        if (!m_file.open(QIODevice::ReadOnly)) {
            fail(QStringLiteral("Cannot read %1: %2").arg(m_savePath, m_file.errorString()));
            return;
        }
        setState(State::Connecting);
        QTimer::singleShot(ListenTimeoutMs, this, [this] {
            if (m_state == State::Connecting)
                fail(QStringLiteral("No one connected to receive the file"));
        });
        return;
    }

    // Passive/reverse offers (port 0) need us to listen instead; not wired to
    // the acceptance flow yet, so refuse rather than silently stall.
    if (m_port == 0) {
        fail(QStringLiteral("Passive DCC offers are not yet supported"));
        return;
    }

    const QIODevice::OpenMode mode =
        m_resumeFrom > 0 ? (QIODevice::WriteOnly | QIODevice::Append)
                         : (QIODevice::WriteOnly | QIODevice::Truncate);
    m_file.setFileName(m_savePath);
    if (!m_file.open(mode)) {
        fail(QStringLiteral("Cannot open %1: %2").arg(m_savePath, m_file.errorString()));
        return;
    }
    m_file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &DccTransfer::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &DccTransfer::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &DccTransfer::onError);

    setState(State::Connecting);
    m_startBytes = qint64(m_transferred);
    m_clock.start();
    m_socket->connectToHost(m_address, m_port);
}

void DccTransfer::onConnected()
{
    setState(State::Active);
}

void DccTransfer::onReadyRead()
{
    const QByteArray chunk = m_socket->readAll();
    if (chunk.isEmpty())
        return;

    // Never write past the advertised size — a peer must not overrun onto disk.
    qint64 writable = chunk.size();
    if (m_fileSize > 0) {
        const quint64 room = m_fileSize - m_transferred;
        if (quint64(writable) > room)
            writable = qint64(room);
    }
    if (writable > 0) {
        if (m_file.write(chunk.constData(), writable) != writable) {
            fail(QStringLiteral("Write failed: %1").arg(m_file.errorString()));
            return;
        }
        m_transferred += quint64(writable);
    }

    // DCC ack: echo the 32-bit big-endian byte count back to the sender.
    quint32 ack = qToBigEndian(quint32(m_transferred & 0xFFFFFFFF));
    m_socket->write(reinterpret_cast<const char *>(&ack), sizeof(ack));
    emit progress();

    if (m_fileSize > 0 && m_transferred >= m_fileSize) {
        m_file.flush();
        m_file.close();
        setState(State::Completed);
        m_socket->disconnectFromHost();
    }
}

void DccTransfer::onPeerConnected()
{
    if (m_socket) { // only serve the first connection
        QTcpSocket *extra = m_server->nextPendingConnection();
        if (extra)
            extra->abort();
        return;
    }
    m_socket = m_server->nextPendingConnection();
    m_server->close(); // stop accepting once we have our receiver
    connect(m_socket, &QTcpSocket::readyRead, this, &DccTransfer::onAckReadyRead);
    connect(m_socket, &QTcpSocket::bytesWritten, this, [this](qint64) { sendChunk(); });
    connect(m_socket, &QTcpSocket::errorOccurred, this, &DccTransfer::onError);

    setState(State::Active);
    m_startBytes = 0;
    m_clock.start();
    sendChunk();
}

void DccTransfer::sendChunk()
{
    if (m_state != State::Active || !m_socket)
        return;
    // Bound the socket's write buffer so a slow receiver applies backpressure
    // instead of letting us buffer the whole file in memory.
    if (m_socket->bytesToWrite() > ChunkBytes * 4)
        return;
    if (m_transferred >= m_fileSize) {
        // All bytes queued; the transfer completes once the receiver has acked
        // everything (onAckReadyRead), or when the socket drains and closes.
        return;
    }
    const QByteArray chunk = m_file.read(ChunkBytes);
    if (chunk.isEmpty()) {
        fail(QStringLiteral("Read error: %1").arg(m_file.errorString()));
        return;
    }
    const qint64 written = m_socket->write(chunk);
    if (written < 0) {
        fail(m_socket->errorString());
        return;
    }
    m_transferred += quint64(written);
    if (written < chunk.size())
        m_file.seek(m_file.pos() - (chunk.size() - written)); // reread the remainder
    emit progress();
}

void DccTransfer::onAckReadyRead()
{
    // The receiver streams back 4-byte big-endian cumulative byte counts.
    const QByteArray acks = m_socket->readAll();
    for (qsizetype i = 0; i + 4 <= acks.size(); i += 4) {
        quint32 value = 0;
        memcpy(&value, acks.constData() + i, 4);
        m_ackedBytes = qFromBigEndian(value);
    }
    if (m_transferred >= m_fileSize
        && (m_ackedBytes >= (m_fileSize & 0xFFFFFFFF) || m_socket->bytesToWrite() == 0)) {
        m_file.close();
        setState(State::Completed);
        m_socket->disconnectFromHost();
    }
}

void DccTransfer::onError()
{
    if (m_state == State::Completed || m_state == State::Cancelled)
        return;
    // A remote close after the whole file has moved is a normal end, in either
    // direction (outgoing: receiver closed after its final ack).
    if (m_fileSize > 0 && m_transferred >= m_fileSize) {
        if (m_file.isOpen())
            m_file.close();
        setState(State::Completed);
        return;
    }
    fail(m_socket ? m_socket->errorString() : QStringLiteral("Connection error"));
}

void DccTransfer::cancel()
{
    if (m_state == State::Completed || m_state == State::Failed)
        return;
    if (m_file.isOpen())
        m_file.close();
    if (m_server)
        m_server->close();
    if (m_socket)
        m_socket->abort();
    setState(State::Cancelled);
}

} // namespace ircade
