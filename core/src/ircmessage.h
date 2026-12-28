#pragma once

#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace ircade {

// One IRC protocol message (RFC 1459/2812 + IRCv3 message-tags).
//
// Parsing is byte-oriented and tolerant: malformed input yields an invalid
// message (empty command), never a crash. Incoming bytes are decoded as UTF-8
// with invalid sequences replaced. Serialization strips CR/LF/NUL from every
// field so untrusted content can never smuggle extra protocol lines
// (security.md §2).
class IrcMessage
{
public:
    // RFC 1459: 512 bytes including CRLF. IRCv3 message-tags: 8191 bytes for
    // the tag section including '@' and the trailing space.
    static constexpr qsizetype MaxBodyBytes = 512;
    static constexpr qsizetype MaxTagBytes = 8191;

    QHash<QString, QString> tags;
    QString prefix;  // full source: "nick!user@host", "server.name", or empty
    QString command; // upper-cased command name or 3-digit numeric
    QStringList params;
    bool forceTrailing = false; // serialize the last param with ':' even if unneeded

    bool isValid() const { return !command.isEmpty(); }
    bool isNumeric() const;

    QString nick() const;
    QString user() const;
    QString host() const;

    QString param(int i) const { return i >= 0 && i < params.size() ? params.at(i) : QString(); }
    QString trailing() const { return params.isEmpty() ? QString() : params.constLast(); }
    QString tag(const QString &key) const { return tags.value(key); }

    // Parse one line (with or without trailing CRLF). Never throws.
    static IrcMessage parse(QByteArrayView line);

    // Wire form including CRLF. CR/LF/NUL are stripped from all fields, spaces
    // are stripped from non-trailing fields, and the body is truncated at a
    // UTF-8 boundary to fit MaxBodyBytes.
    QByteArray serialized() const;

    static QString unescapeTagValue(QByteArrayView value);
    static QByteArray escapeTagValue(QStringView value);

    // Truncate UTF-8 bytes to at most maxBytes without splitting a codepoint.
    static QByteArray truncateUtf8(QByteArray bytes, qsizetype maxBytes);
};

} // namespace ircade

Q_DECLARE_METATYPE(ircade::IrcMessage)
