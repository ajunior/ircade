#pragma once

#include "dcc.h"
#include "dccchat.h"
#include "dcctransfer.h"

#include <QAbstractListModel>

namespace ircade {

// Owns DCC state for the whole client: the confirmed-transfer list (a model
// the UI binds to) and the policy for turning a remote offer into a transfer.
//
// The security-critical rule (security.md §3) lives here: an incoming offer is
// NEVER auto-accepted. handleOffer() only records the offer and emits
// offerReceived(); a transfer or chat is created solely by acceptSend()/
// acceptChat(), which the UI calls after the user confirms. Downloads are
// confined to one directory and filenames are sanitized before use.
class DccManager : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString downloadDir READ downloadDir WRITE setDownloadDir NOTIFY downloadDirChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        FileNameRole = Qt::UserRole + 1,
        PeerRole,
        IncomingRole,
        FileSizeRole,
        TransferredRole,
        StateRole,
        RateRole,
        ErrorRole,
        TransferRole,
    };

    // An offer awaiting the user's decision.
    struct PendingOffer
    {
        quint64 id = 0;
        QString peer;      // nick!user@host
        QString peerNick;
        dcc::Offer offer;
        QString proposedPath; // for SEND: where it would be saved (sanitized)
        quint64 resumeFrom = 0;
    };

    explicit DccManager(const QString &downloadDir = {}, QObject *parent = nullptr);

    QString downloadDir() const { return m_downloadDir; }
    void setDownloadDir(const QString &dir);
    int count() const { return int(m_transfers.size()); }

    // Listen-port range for transfers/chats we originate (security.md §3).
    void setPortRange(quint16 low, quint16 high);
    quint16 portLow() const { return m_portLow; }
    quint16 portHigh() const { return m_portHigh; }

    // Create an outgoing file transfer that listens for the peer. Returns null
    // if the file is unreadable or no port could be bound; on success it is
    // tracked and its listenPort() is ready for the caller to build the offer.
    DccTransfer *offerFile(const QString &peerNick, const QString &filePath);

    // Called by Network when a "DCC ..." CTCP arrives. Returns the offer id, or
    // 0 if the payload was malformed. Does not act on the offer.
    quint64 handleOffer(const QString &peerPrefix, const QString &peerNick,
                        const dcc::Offer &offer);

    PendingOffer pendingOffer(quint64 id) const { return m_pending.value(id); }

    // User decisions. resume=true continues a partial file if one exists.
    Q_INVOKABLE ircade::DccTransfer *acceptSend(quint64 offerId, bool resume);
    Q_INVOKABLE ircade::DccChat *acceptChat(quint64 offerId);
    Q_INVOKABLE void declineOffer(quint64 offerId);
    Q_INVOKABLE void removeTransfer(int row);
    Q_INVOKABLE void clearFinished();

    // Resolve where an incoming file would land, confined to downloadDir. The
    // returned path is always inside downloadDir; collisions get " (n)" suffixes
    // unless resuming. resumeFrom is set to the size of an existing partial file
    // when resume is requested.
    QString resolveSavePath(const QString &rawFileName, bool resume, quint64 *resumeFrom) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void offerReceived(quint64 id, const QString &peerNick, int type, const QString &fileName,
                       quint64 fileSize);
    void transferAdded(ircade::DccTransfer *transfer);
    void downloadDirChanged();
    void countChanged();

private:
    void track(DccTransfer *transfer);
    int rowOf(const DccTransfer *transfer) const;

    QString m_downloadDir;
    quint16 m_portLow = 1024;
    quint16 m_portHigh = 65535;
    quint64 m_nextId = 1;
    QHash<quint64, PendingOffer> m_pending;
    QList<DccTransfer *> m_transfers;
};

} // namespace ircade
