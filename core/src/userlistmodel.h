#pragma once

#include "isupport.h"

#include <QAbstractListModel>

namespace ircade {

struct ChannelUser
{
    QString nick;
    QString user;
    QString host;
    QString account;
    QString modes; // status mode letters held, e.g. "ov"
    bool away = false;
};

// Nick list for one channel, kept sorted by (status rank, folded nick).
// Sort rules and prefix symbols come from the network's Isupport, which
// outlives every channel model.
class UserListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QString modeSummary READ modeSummary NOTIFY countChanged)

public:
    enum Roles {
        NickRole = Qt::UserRole + 1,
        PrefixRole, // highest status char, e.g. "@"
        ModesRole,
        AwayRole,
        GroupRole, // display section: "Operators", "Voiced", "Users", ...
    };

    explicit UserListModel(QObject *parent = nullptr);

    void setIsupport(const Isupport *isupport) { m_isupport = isupport; }

    void setUsers(const QList<ChannelUser> &users); // NAMES replace
    void addUser(const ChannelUser &user);
    void removeUser(const QString &nick);
    void renameUser(const QString &from, const QString &to);
    void applyStatusMode(QChar mode, bool set, const QString &nick);
    void setAway(const QString &nick, bool away);
    void setHostmask(const QString &nick, const QString &user, const QString &host);
    void clear();

    bool contains(const QString &nick) const { return indexOf(nick) >= 0; }
    ChannelUser userInfo(const QString &nick) const;
    QString highestPrefix(const QString &nick) const;
    QStringList nicks() const;
    int count() const { return int(m_users.size()); }
    QString modeSummary() const;
    Q_INVOKABLE int groupCount(const QString &group) const;

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void countChanged();

private:
    int indexOf(const QString &nick) const;
    int insertionIndex(const ChannelUser &user) const;
    int rank(const ChannelUser &user) const;
    QString highestPrefixOf(const ChannelUser &user) const;
    static QString groupLabelForPrefix(const QString &prefix);
    void reinsert(int row); // after a change that affects sort order

    const Isupport *m_isupport = nullptr;
    QList<ChannelUser> m_users;
};

} // namespace ircade
