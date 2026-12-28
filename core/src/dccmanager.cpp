#include "dccmanager.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace ircade {

DccManager::DccManager(const QString &downloadDir, QObject *parent)
    : QAbstractListModel(parent)
{
    m_downloadDir = downloadDir.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)
            + QStringLiteral("/ircade")
        : downloadDir;
}

void DccManager::setDownloadDir(const QString &dir)
{
    if (dir.isEmpty() || dir == m_downloadDir)
        return;
    m_downloadDir = dir;
    emit downloadDirChanged();
}

quint64 DccManager::handleOffer(const QString &peerPrefix, const QString &peerNick,
                                const dcc::Offer &offer)
{
    if (offer.type == dcc::Type::Unknown)
        return 0;
    // RESUME/ACCEPT belong to an in-flight transfer's control channel; the
    // simple accept flow here doesn't negotiate them as fresh offers.
    if (offer.type == dcc::Type::Resume || offer.type == dcc::Type::Accept)
        return 0;

    PendingOffer pending;
    pending.id = m_nextId++;
    pending.peer = peerPrefix;
    pending.peerNick = peerNick;
    pending.offer = offer;
    if (offer.type == dcc::Type::Send) {
        pending.proposedPath =
            resolveSavePath(offer.argument, /*resume=*/false, /*resumeFrom=*/nullptr);
    }
    m_pending.insert(pending.id, pending);

    emit offerReceived(pending.id, peerNick, int(offer.type),
                       dcc::sanitizeFileName(offer.argument), offer.fileSize);
    return pending.id;
}

QString DccManager::resolveSavePath(const QString &rawFileName, bool resume,
                                    quint64 *resumeFrom) const
{
    if (resumeFrom)
        *resumeFrom = 0;

    const QString safeName = dcc::sanitizeFileName(rawFileName);
    const QDir dir(m_downloadDir);
    const QString base = dir.absoluteFilePath(safeName);

    // Absolute defence: the resolved path must stay inside downloadDir even if
    // sanitizeFileName were ever bypassed (canonical prefix check).
    const QString dirCanon = QDir::cleanPath(dir.absolutePath()) + u'/';
    if (!(QDir::cleanPath(base) + u'/').startsWith(dirCanon))
        return dir.absoluteFilePath(QStringLiteral("dcc-download"));

    if (resume) {
        const QFileInfo info(base);
        if (info.exists() && info.isFile()) {
            if (resumeFrom)
                *resumeFrom = quint64(info.size());
            return base; // append to the existing partial file
        }
    }

    // No resume: never overwrite. Add " (n)" before the extension on collision.
    if (!QFileInfo::exists(base))
        return base;
    const QFileInfo info(base);
    const QString stem = info.completeBaseName();
    const QString suffix = info.suffix().isEmpty() ? QString() : u'.' + info.suffix();
    for (int n = 1; n < 10000; ++n) {
        const QString candidate =
            dir.absoluteFilePath(QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(suffix));
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
    return base;
}

DccTransfer *DccManager::acceptSend(quint64 offerId, bool resume)
{
    const auto it = m_pending.constFind(offerId);
    if (it == m_pending.cend() || it->offer.type != dcc::Type::Send)
        return nullptr;
    const PendingOffer pending = it.value();
    m_pending.erase(it);

    QDir().mkpath(m_downloadDir);
    QFile::setPermissions(m_downloadDir,
                          QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);

    quint64 resumeFrom = 0;
    const QString path = resolveSavePath(pending.offer.argument, resume, &resumeFrom);

    DccTransfer *transfer =
        DccTransfer::incomingFrom(pending.peerNick, pending.offer, path, resumeFrom, this);
    track(transfer);
    return transfer;
}

DccChat *DccManager::acceptChat(quint64 offerId)
{
    const auto it = m_pending.constFind(offerId);
    if (it == m_pending.cend() || it->offer.type != dcc::Type::Chat)
        return nullptr;
    const PendingOffer pending = it.value();
    m_pending.erase(it);
    return DccChat::connectTo(pending.peerNick, pending.offer, this);
}

void DccManager::declineOffer(quint64 offerId)
{
    m_pending.remove(offerId);
}

void DccManager::setPortRange(quint16 low, quint16 high)
{
    if (low == 0 || high < low)
        return;
    m_portLow = low;
    m_portHigh = high;
}

DccTransfer *DccManager::offerFile(const QString &peerNick, const QString &filePath)
{
    DccTransfer *transfer =
        DccTransfer::outgoingFile(peerNick, filePath, m_portLow, m_portHigh, this);
    if (transfer)
        track(transfer);
    return transfer;
}

void DccManager::track(DccTransfer *transfer)
{
    const int row = int(m_transfers.size());
    beginInsertRows({}, row, row);
    m_transfers.append(transfer);
    endInsertRows();
    emit countChanged();

    const auto touch = [this, transfer](const QList<int> &roles) {
        const int r = rowOf(transfer);
        if (r >= 0)
            emit dataChanged(index(r), index(r), roles);
    };
    connect(transfer, &DccTransfer::progress, this,
            [touch] { touch({TransferredRole, RateRole}); });
    connect(transfer, &DccTransfer::stateChanged, this,
            [touch] { touch({StateRole, ErrorRole}); });
    emit transferAdded(transfer);
}

int DccManager::rowOf(const DccTransfer *transfer) const
{
    return int(m_transfers.indexOf(const_cast<DccTransfer *>(transfer)));
}

void DccManager::removeTransfer(int row)
{
    if (row < 0 || row >= m_transfers.size())
        return;
    DccTransfer *transfer = m_transfers.at(row);
    transfer->cancel();
    beginRemoveRows({}, row, row);
    m_transfers.removeAt(row);
    endRemoveRows();
    emit countChanged();
    transfer->deleteLater();
}

void DccManager::clearFinished()
{
    bool removed = false;
    for (int i = int(m_transfers.size()) - 1; i >= 0; --i) {
        const DccTransfer::State s = m_transfers.at(i)->state();
        if (s == DccTransfer::State::Completed || s == DccTransfer::State::Failed
            || s == DccTransfer::State::Cancelled) {
            DccTransfer *transfer = m_transfers.at(i);
            beginRemoveRows({}, i, i);
            m_transfers.removeAt(i);
            endRemoveRows();
            transfer->deleteLater();
            removed = true;
        }
    }
    if (removed)
        emit countChanged();
}

int DccManager::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_transfers.size());
}

QVariant DccManager::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_transfers.size())
        return {};
    DccTransfer *t = m_transfers.at(index.row());
    switch (role) {
    case FileNameRole: return t->fileName();
    case PeerRole: return t->peer();
    case IncomingRole: return t->incoming();
    case FileSizeRole: return t->fileSize();
    case TransferredRole: return t->transferred();
    case StateRole: return t->stateInt();
    case RateRole: return t->rate();
    case ErrorRole: return t->error();
    case TransferRole: return QVariant::fromValue(t);
    default: return {};
    }
}

QHash<int, QByteArray> DccManager::roleNames() const
{
    return {
        {FileNameRole, "fileName"},   {PeerRole, "peer"},
        {IncomingRole, "incoming"},   {FileSizeRole, "fileSize"},
        {TransferredRole, "transferred"}, {StateRole, "xferState"},
        {RateRole, "rate"},           {ErrorRole, "error"},
        {TransferRole, "transfer"},
    };
}

} // namespace ircade
