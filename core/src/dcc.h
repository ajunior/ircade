#pragma once

#include <QHostAddress>
#include <QMetaType>
#include <QString>

#include <optional>

namespace ircade::dcc {

// Parsing and safety helpers for DCC (Direct Client-to-Client). DCC offers
// arrive as CTCP messages inside PRIVMSG; every field here comes from a remote
// peer and is therefore hostile input (security.md §3). Nothing in this file
// opens a socket or touches the filesystem — that stays in the transfer layer
// so these rules can be unit-tested in isolation.

enum class Type { Unknown, Chat, Send, Resume, Accept };

struct Offer
{
    Type type = Type::Unknown;
    QString argument;      // CHAT: "chat"; SEND: the (raw, unsanitized) filename
    QHostAddress address;  // peer address, or null for passive/reverse offers
    quint16 port = 0;      // 0 means a passive (reverse) offer awaiting our listen
    quint64 fileSize = 0;  // SEND only
    quint64 position = 0;  // RESUME/ACCEPT: byte offset to resume from
    quint32 token = 0;     // passive-DCC token (0 = not a passive offer)
    bool passive = false;
};

// Parse the parameters of a "DCC ..." CTCP payload (the text after "DCC ").
// Returns nullopt for anything malformed or unrecognized.
std::optional<Offer> parse(QStringView ctcpParams);

// Build the CTCP payload (without the surrounding \x01) for an offer we send.
QString buildChat(const QHostAddress &address, quint16 port);
QString buildSend(const QString &fileName, const QHostAddress &address, quint16 port,
                  quint64 fileSize);
QString buildResume(const QString &fileName, quint16 port, quint64 position);
QString buildAccept(const QString &fileName, quint16 port, quint64 position);

// Classic DCC encodes IPv4 as a 32-bit integer in host byte order. IPv6 is
// sent as a plain textual address (a widely-supported extension).
QString encodeAddress(const QHostAddress &address);
std::optional<QHostAddress> decodeAddress(QStringView token);

// Reduce a peer-supplied filename to a safe basename for a download directory:
// strips any path component, control characters, leading dots and Windows
// reserved names; collapses to a non-empty fallback. Never returns a name that
// contains '/', '\\', or is "." / "..".
QString sanitizeFileName(QStringView rawName);

// A DCC filename with spaces is wrapped in double quotes on the wire.
QString quoteFileName(const QString &fileName);

} // namespace ircade::dcc

Q_DECLARE_METATYPE(ircade::dcc::Offer)
