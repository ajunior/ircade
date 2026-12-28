#include "userlistmodel.h"

namespace ircade {

static const Isupport &fallbackIsupport()
{
    static const Isupport s;
    return s;
}

UserListModel::UserListModel(QObject *parent) : QAbstractListModel(parent) {}

int UserListModel::rank(const ChannelUser &user) const
{
    const Isupport &is = m_isupport ? *m_isupport : fallbackIsupport();
    // Highest (lowest index) status mode held; users with none sort last.
    for (qsizetype i = 0; i < is.prefixModes().size(); ++i)
        if (user.modes.contains(is.prefixModes().at(i)))
            return int(i);
    return int(is.prefixModes().size());
}

QString UserListModel::highestPrefixOf(const ChannelUser &user) const
{
    const Isupport &is = m_isupport ? *m_isupport : fallbackIsupport();
    const int r = rank(user);
    if (r >= is.prefixChars().size())
        return {};
    return QString(is.prefixChars().at(r));
}

int UserListModel::indexOf(const QString &nick) const
{
    const Isupport &is = m_isupport ? *m_isupport : fallbackIsupport();
    for (qsizetype i = 0; i < m_users.size(); ++i)
        if (is.same(m_users.at(i).nick, nick))
            return int(i);
    return -1;
}

int UserListModel::insertionIndex(const ChannelUser &user) const
{
    const Isupport &is = m_isupport ? *m_isupport : fallbackIsupport();
    const int r = rank(user);
    const QString folded = is.fold(user.nick);
    int lo = 0;
    for (; lo < m_users.size(); ++lo) {
        const ChannelUser &other = m_users.at(lo);
        const int otherRank = rank(other);
        if (otherRank > r)
            break;
        if (otherRank == r && is.fold(other.nick) > folded)
            break;
    }
    return lo;
}

QString UserListModel::groupLabelForPrefix(const QString &prefix)
{
    if (prefix == QLatin1String("~")) return QStringLiteral("Owners");
    if (prefix == QLatin1String("&")) return QStringLiteral("Admins");
    if (prefix == QLatin1String("@")) return QStringLiteral("Operators");
    if (prefix == QLatin1String("%")) return QStringLiteral("Half-ops");
    if (prefix == QLatin1String("+")) return QStringLiteral("Voiced");
    return QStringLiteral("Users");
}

QString UserListModel::modeSummary() const
{
    int ops = 0;
    int voiced = 0;
    for (const ChannelUser &u : m_users) {
        const QString p = highestPrefixOf(u);
        if (p == QLatin1String("~") || p == QLatin1String("&") || p == QLatin1String("@")
            || p == QLatin1String("%"))
            ++ops;
        else if (p == QLatin1String("+"))
            ++voiced;
    }
    QStringList parts;
    if (ops > 0)
        parts += QStringLiteral("@%1 ops").arg(ops);
    if (voiced > 0)
        parts += QStringLiteral("+%1 voiced").arg(voiced);
    return parts.join(QStringLiteral("  "));
}

int UserListModel::groupCount(const QString &group) const
{
    int n = 0;
    for (const ChannelUser &u : m_users) {
        if (groupLabelForPrefix(highestPrefixOf(u)) == group)
            ++n;
    }
    return n;
}

void UserListModel::setUsers(const QList<ChannelUser> &users)
{
    beginResetModel();
    m_users = users;
    std::sort(m_users.begin(), m_users.end(), [this](const ChannelUser &a, const ChannelUser &b) {
        const Isupport &is = m_isupport ? *m_isupport : fallbackIsupport();
        const int ra = rank(a), rb = rank(b);
        return ra != rb ? ra < rb : is.fold(a.nick) < is.fold(b.nick);
    });
    endResetModel();
    emit countChanged();
}

void UserListModel::addUser(const ChannelUser &user)
{
    if (contains(user.nick))
        return;
    const int row = insertionIndex(user);
    beginInsertRows({}, row, row);
    m_users.insert(row, user);
    endInsertRows();
    emit countChanged();
}

void UserListModel::removeUser(const QString &nick)
{
    const int row = indexOf(nick);
    if (row < 0)
        return;
    beginRemoveRows({}, row, row);
    m_users.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

void UserListModel::reinsert(int row)
{
    ChannelUser user = m_users.at(row);
    beginRemoveRows({}, row, row);
    m_users.removeAt(row);
    endRemoveRows();
    const int newRow = insertionIndex(user);
    beginInsertRows({}, newRow, newRow);
    m_users.insert(newRow, user);
    endInsertRows();
}

void UserListModel::renameUser(const QString &from, const QString &to)
{
    const int row = indexOf(from);
    if (row < 0)
        return;
    m_users[row].nick = to;
    reinsert(row);
}

void UserListModel::applyStatusMode(QChar mode, bool set, const QString &nick)
{
    const int row = indexOf(nick);
    if (row < 0)
        return;
    QString &modes = m_users[row].modes;
    if (set && !modes.contains(mode))
        modes += mode;
    else if (!set)
        modes.remove(mode);
    else
        return;
    reinsert(row);
    emit countChanged();
}

void UserListModel::setAway(const QString &nick, bool away)
{
    const int row = indexOf(nick);
    if (row < 0 || m_users.at(row).away == away)
        return;
    m_users[row].away = away;
    emit dataChanged(index(row), index(row), {AwayRole});
}

void UserListModel::setHostmask(const QString &nick, const QString &user, const QString &host)
{
    const int row = indexOf(nick);
    if (row < 0)
        return;
    m_users[row].user = user;
    m_users[row].host = host;
}

void UserListModel::clear()
{
    beginResetModel();
    m_users.clear();
    endResetModel();
    emit countChanged();
}

ChannelUser UserListModel::userInfo(const QString &nick) const
{
    const int row = indexOf(nick);
    return row < 0 ? ChannelUser{} : m_users.at(row);
}

QString UserListModel::highestPrefix(const QString &nick) const
{
    const int row = indexOf(nick);
    return row < 0 ? QString() : highestPrefixOf(m_users.at(row));
}

QStringList UserListModel::nicks() const
{
    QStringList out;
    out.reserve(m_users.size());
    for (const ChannelUser &u : m_users)
        out += u.nick;
    return out;
}

int UserListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_users.size());
}

QVariant UserListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_users.size())
        return {};
    const ChannelUser &u = m_users.at(index.row());
    switch (role) {
    case NickRole: return u.nick;
    case PrefixRole: return highestPrefixOf(u);
    case ModesRole: return u.modes;
    case AwayRole: return u.away;
    case GroupRole: return groupLabelForPrefix(highestPrefixOf(u));
    default: return {};
    }
}

QHash<int, QByteArray> UserListModel::roleNames() const
{
    return {
        {NickRole, "nick"},     {PrefixRole, "prefix"}, {ModesRole, "modes"},
        {AwayRole, "away"},     {GroupRole, "group"},
    };
}

} // namespace ircade
