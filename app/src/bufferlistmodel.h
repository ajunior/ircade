#pragma once

#include "client.h"

#include <QAbstractListModel>

namespace ircade {

// Flat model of every buffer across all networks, in sidebar order
// (per network: server console first, then channels/queries as created).
// The QML sidebar groups rows visually via the networkName role.
class BufferListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int statusRevision READ statusRevision NOTIFY networkStatusChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        NetworkNameRole,
        TypeRole, // int(Buffer::Type)
        UnreadRole,
        HighlightRole,
    };

    explicit BufferListModel(Client *client, QObject *parent = nullptr);

    Buffer *bufferAt(int row) const;
    Network *networkAt(int row) const;
    int rowOf(const Buffer *buffer) const;
    int statusRevision() const { return m_statusRevision; }
    Q_INVOKABLE QVariantMap networkStatus(const QString &networkName) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void networkStatusChanged();

private:
    struct Row
    {
        Network *network;
        Buffer *buffer;
    };

    void watchNetwork(Network *network);
    void addBuffer(Network *network, Buffer *buffer);
    void dropBuffer(Buffer *buffer);
    void touch(const QObject *buffer, const QList<int> &roles);

    Client *m_client;
    QList<Row> m_rows;
    int m_statusRevision = 0;
};

} // namespace ircade
