#pragma once

#include "dcc.h"

#include <QElapsedTimer>
#include <QFile>
#include <QObject>
#include <QTcpServer>
#include <QTcpSocket>

namespace ircade {

// A single DCC file transfer (incoming or outgoing). Confirmation is the
// caller's responsibility: nothing here connects, listens or writes to disk
// until start() is called, and an incoming transfer is only constructed after
// the user accepts the offer (security.md §3).
class DccTransfer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString fileName READ fileName CONSTANT)
    Q_PROPERTY(QString peer READ peer CONSTANT)
    Q_PROPERTY(bool incoming READ incoming CONSTANT)
    Q_PROPERTY(quint64 fileSize READ fileSize CONSTANT)
    Q_PROPERTY(quint64 transferred READ transferred NOTIFY progress)
    Q_PROPERTY(int state READ stateInt NOTIFY stateChanged)
    Q_PROPERTY(QString error READ error NOTIFY stateChanged)
    Q_PROPERTY(double rateBytesPerSec READ rate NOTIFY progress)

public:
    enum class State { Pending, Connecting, Active, Completed, Failed, Cancelled };
    Q_ENUM(State)

    // Incoming: connect out to the sender and write to savePath.
    static DccTransfer *incomingFrom(const QString &peer, const dcc::Offer &offer,
                                     const QString &savePath, quint64 resumeFrom,
                                     QObject *parent = nullptr);

    // Outgoing: listen on a port in [portLow, portHigh] and serve filePath to
    // the first peer that connects. Returns null if no port could be bound or
    // the file can't be read. The bound port is available via listenPort()
    // immediately, so the caller can build the DCC SEND offer.
    static DccTransfer *outgoingFile(const QString &peer, const QString &filePath,
                                     quint16 portLow, quint16 portHigh,
                                     QObject *parent = nullptr);

    quint16 listenPort() const { return m_listenPort; }

    QString fileName() const { return m_fileName; }
    QString savePath() const { return m_savePath; }
    QString peer() const { return m_peer; }
    bool incoming() const { return m_incoming; }
    quint64 fileSize() const { return m_fileSize; }
    quint64 transferred() const { return m_transferred; }
    State state() const { return m_state; }
    int stateInt() const { return int(m_state); }
    QString error() const { return m_error; }
    double rate() const;

    Q_INVOKABLE void start();
    Q_INVOKABLE void cancel();

signals:
    void progress();
    void stateChanged();

private slots:
    void onConnected();
    void onReadyRead();
    void onError();
    void onPeerConnected(); // outgoing: a receiver connected to our listener
    void sendChunk();       // outgoing: push the next block
    void onAckReadyRead();  // outgoing: consume the receiver's byte-count acks

private:
    explicit DccTransfer(QObject *parent);
    void setState(State state);
    void fail(const QString &reason);

    bool m_incoming = true;
    QString m_fileName;
    QString m_savePath;
    QString m_peer;
    QHostAddress m_address;
    quint16 m_port = 0;
    quint16 m_listenPort = 0;
    quint64 m_fileSize = 0;
    quint64 m_transferred = 0;
    quint64 m_resumeFrom = 0;
    quint64 m_ackedBytes = 0;

    State m_state = State::Pending;
    QString m_error;
    QTcpSocket *m_socket = nullptr;
    QTcpServer *m_server = nullptr; // outgoing only
    QFile m_file;
    QElapsedTimer m_clock;
    qint64 m_startBytes = 0;

    static constexpr qint64 ChunkBytes = 64 * 1024;
    static constexpr int ListenTimeoutMs = 120000;
};

} // namespace ircade
