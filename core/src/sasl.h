#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace ircade::sasl {

// PLAIN mechanism payload (RFC 4616): authzid NUL authcid NUL passwd.
// Only ever sent over TLS (enforced by IrcConnection, security.md §4).
QByteArray plainPayload(const QString &authcid, const QString &password,
                        const QString &authzid = {});

// Split a base64 payload into AUTHENTICATE argument chunks: 400 bytes each;
// an empty payload — and a payload whose last chunk is exactly 400 bytes —
// requires a final "+".
QList<QByteArray> chunks(const QByteArray &base64Payload);

} // namespace ircade::sasl
