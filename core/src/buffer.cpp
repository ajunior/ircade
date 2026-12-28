#include "buffer.h"

#include "textutil.h"
#include "userlistmodel.h"

namespace ircade {

Buffer::Buffer(Type type, const QString &name, QObject *parent)
    : QAbstractListModel(parent), m_type(type), m_name(name)
{
    if (type == Type::Channel)
        m_users = new UserListModel(this);
}

void Buffer::rename(const QString &name)
{
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
}

void Buffer::setTopic(const QString &topic)
{
    const QString clean = sanitizeForDisplay(topic);
    if (m_topic == clean)
        return;
    m_topic = clean;
    emit topicChanged();
}

void Buffer::appendLine(const QString &kind, const QString &nick, const QString &text,
                        const QString &prefix, const QDateTime &when)
{
    // Terminal-escape / control-code defence for anything server- or peer-sourced
    // that reaches the UI (security.md §2). mIRC formatting codes are preserved.
    Line line;
    line.kind = kind;
    line.nick = sanitizeForDisplay(nick);
    line.text = sanitizeForDisplay(text);
    line.prefix = prefix;
    line.time = (when.isValid() ? when.toLocalTime() : QDateTime::currentDateTime())
                    .toString(QStringLiteral("hh:mm"));

    if (m_lines.size() >= MaxLines) {
        const int drop = MaxLines / 10;
        beginRemoveRows({}, 0, drop - 1);
        m_lines.remove(0, drop);
        endRemoveRows();
    }

    beginInsertRows({}, int(m_lines.size()), int(m_lines.size()));
    m_lines.append(line);
    endInsertRows();
    emit lineAppended(line);
    emit lineAdded(toMap(line));
}

void Buffer::registerActivity(bool highlight)
{
    ++m_unreadCount;
    if (highlight)
        m_hasHighlight = true;
    emit unreadChanged();
}

void Buffer::markRead()
{
    if (m_unreadCount == 0 && !m_hasHighlight)
        return;
    m_unreadCount = 0;
    m_hasHighlight = false;
    emit unreadChanged();
}

QVariantMap Buffer::toMap(const Line &line)
{
    return {
        {QStringLiteral("kind"), line.kind},     {QStringLiteral("time"), line.time},
        {QStringLiteral("nick"), line.nick},     {QStringLiteral("text"), line.text},
        {QStringLiteral("prefix"), line.prefix},
    };
}

QVariantList Buffer::lineArray() const
{
    QVariantList out;
    out.reserve(m_lines.size());
    for (const Line &line : m_lines)
        out.append(toMap(line));
    return out;
}

QObject *Buffer::userModelObject() const
{
    return m_users;
}

int Buffer::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_lines.size());
}

QVariant Buffer::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_lines.size())
        return {};
    const Line &l = m_lines.at(index.row());
    switch (role) {
    case KindRole: return l.kind;
    case TimeRole: return l.time;
    case NickRole: return l.nick;
    case TextRole: return l.text;
    case PrefixRole: return l.prefix;
    default: return {};
    }
}

QHash<int, QByteArray> Buffer::roleNames() const
{
    return {
        {KindRole, "kind"}, {TimeRole, "time"},     {NickRole, "nick"},
        {TextRole, "text"}, {PrefixRole, "prefix"},
    };
}

} // namespace ircade
