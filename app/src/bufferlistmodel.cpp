#include "bufferlistmodel.h"

namespace ircade {

BufferListModel::BufferListModel(Client *client, QObject *parent)
    : QAbstractListModel(parent), m_client(client)
{
    for (Network *network : client->networks())
        watchNetwork(network);
    connect(client, &Client::networkAdded, this, &BufferListModel::watchNetwork);
    connect(client, &Client::networkAboutToBeRemoved, this, [this](Network *network) {
        for (Buffer *buffer : network->buffers())
            dropBuffer(buffer);
    });
}

void BufferListModel::watchNetwork(Network *network)
{
    for (Buffer *buffer : network->buffers())
        addBuffer(network, buffer);
    connect(network, &Network::bufferAdded, this,
            [this, network](Buffer *buffer) { addBuffer(network, buffer); });
    connect(network, &Network::bufferAboutToBeRemoved, this, &BufferListModel::dropBuffer);
    connect(network, &Network::connectionStateChanged, this, [this] {
        ++m_statusRevision;
        emit networkStatusChanged();
    });
    ++m_statusRevision;
    emit networkStatusChanged();
}

QVariantMap BufferListModel::networkStatus(const QString &networkName) const
{
    for (Network *network : m_client->networks()) {
        if (network->name() == networkName) {
            const auto st = network->connectionState();
            return {
                {QStringLiteral("connected"), st == IrcConnection::State::Ready},
                {QStringLiteral("connecting"),
                 st == IrcConnection::State::Connecting
                     || st == IrcConnection::State::Registering},
                {QStringLiteral("tls"), network->usesTls()},
                {QStringLiteral("tlsProtocol"), network->tlsProtocol()},
                {QStringLiteral("sasl"), network->isSaslAuthenticated()},
                {QStringLiteral("state"), int(st)},
            };
        }
    }
    return {
        {QStringLiteral("connected"), false},
        {QStringLiteral("connecting"), false},
        {QStringLiteral("tls"), true},
        {QStringLiteral("tlsProtocol"), QString()},
        {QStringLiteral("sasl"), false},
        {QStringLiteral("state"), 0},
    };
}

void BufferListModel::addBuffer(Network *network, Buffer *buffer)
{
    // Insert at the end of this network's block to keep networks contiguous.
    int row = int(m_rows.size());
    for (int i = int(m_rows.size()) - 1; i >= 0; --i) {
        if (m_rows.at(i).network == network) {
            row = i + 1;
            break;
        }
    }
    beginInsertRows({}, row, row);
    m_rows.insert(row, {network, buffer});
    endInsertRows();

    connect(buffer, &Buffer::unreadChanged, this,
            [this, buffer] { touch(buffer, {UnreadRole, HighlightRole}); });
    connect(buffer, &Buffer::nameChanged, this, [this, buffer] { touch(buffer, {NameRole}); });
}

void BufferListModel::dropBuffer(Buffer *buffer)
{
    const int row = rowOf(buffer);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_rows.removeAt(row);
    endRemoveRows();
    buffer->disconnect(this);
}

void BufferListModel::touch(const QObject *buffer, const QList<int> &roles)
{
    const int row = rowOf(static_cast<const Buffer *>(buffer));
    if (row >= 0)
        emit dataChanged(index(row), index(row), roles);
}

int BufferListModel::rowOf(const Buffer *buffer) const
{
    for (qsizetype i = 0; i < m_rows.size(); ++i)
        if (m_rows.at(i).buffer == buffer)
            return int(i);
    return -1;
}

Buffer *BufferListModel::bufferAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row).buffer : nullptr;
}

Network *BufferListModel::networkAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row).network : nullptr;
}

int BufferListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant BufferListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case NameRole: return row.buffer->name();
    case NetworkNameRole: return row.network->name();
    case TypeRole: return row.buffer->bufferTypeInt();
    case UnreadRole: return row.buffer->unreadCount();
    case HighlightRole: return row.buffer->hasHighlight();
    default: return {};
    }
}

QHash<int, QByteArray> BufferListModel::roleNames() const
{
    return {
        {NameRole, "name"},     {NetworkNameRole, "networkName"}, {TypeRole, "type"},
        {UnreadRole, "unread"}, {HighlightRole, "highlight"},
    };
}

} // namespace ircade
