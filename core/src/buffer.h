#pragma once

#include <QAbstractListModel>
#include <QDateTime>

namespace ircade {

class UserListModel;

// One conversation surface: the server console, a channel, or a query.
// Rows are display lines shaped for Mahina's IrcTextView
// ({kind, time, nick, text, prefix}); a bounded ring so a flood can't grow
// memory without limit (security.md §6).
class Buffer : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(int bufferType READ bufferTypeInt CONSTANT)
    Q_PROPERTY(QString topic READ topic NOTIFY topicChanged)
    Q_PROPERTY(QString modes READ modes NOTIFY modesChanged)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY unreadChanged)
    Q_PROPERTY(bool hasHighlight READ hasHighlight NOTIFY unreadChanged)
    Q_PROPERTY(QObject *userModel READ userModelObject CONSTANT)

public:
    enum class Type { Server, Channel, Query };
    Q_ENUM(Type)

    enum Roles {
        KindRole = Qt::UserRole + 1,
        TimeRole,
        DateRole,
        NickRole,
        TextRole,
        PrefixRole,
    };

    struct Line
    {
        QString kind; // IrcTextView kinds: message/action/notice/join/part/quit/...
        QString time;
        QString date; // ISO yyyy-MM-dd (local time)
        QString nick;
        QString text;
        QString prefix;
    };

    static constexpr int MaxLines = 5000;

    Buffer(Type type, const QString &name, QObject *parent = nullptr);

    Type bufferType() const { return m_type; }
    int bufferTypeInt() const { return int(m_type); }
    QString name() const { return m_name; }
    void rename(const QString &name); // nick change on a query buffer

    QString topic() const { return m_topic; }
    void setTopic(const QString &topic);

    QString modes() const { return m_modes; }
    void setModes(const QString &modes);
    void applyMode(QChar mode, bool set);

    UserListModel *users() const { return m_users; } // null unless Channel
    QObject *userModelObject() const;

    void appendLine(const QString &kind, const QString &nick, const QString &text,
                    const QString &prefix = {}, const QDateTime &when = {});

    // Activity badges, managed by the UI controller (which knows what's focused).
    int unreadCount() const { return m_unreadCount; }
    bool hasHighlight() const { return m_hasHighlight; }
    void registerActivity(bool highlight);
    Q_INVOKABLE void markRead();

    // Lines in the {kind, time, nick, text, prefix} shape IrcTextView expects.
    Q_INVOKABLE QVariantList lineArray() const;
    static QVariantMap toMap(const Line &line);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

signals:
    void nameChanged();
    void topicChanged();
    void modesChanged();
    void lineAppended(const ircade::Buffer::Line &line);
    void lineAdded(const QVariantMap &line); // QML-friendly twin of lineAppended
    void unreadChanged();

private:
    Type m_type;
    QString m_name;
    QString m_topic;
    QString m_modes;
    QList<Line> m_lines;
    UserListModel *m_users = nullptr;
    int m_unreadCount = 0;
    bool m_hasHighlight = false;
};

} // namespace ircade
