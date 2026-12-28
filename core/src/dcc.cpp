#include "dcc.h"

#include <QRegularExpression>
#include <QStringList>

namespace ircade::dcc {

QString encodeAddress(const QHostAddress &address)
{
    bool ok = false;
    const quint32 v4 = address.toIPv4Address(&ok);
    if (ok)
        return QString::number(v4);
    return address.toString(); // IPv6: textual form
}

std::optional<QHostAddress> decodeAddress(QStringView token)
{
    if (token.isEmpty())
        return std::nullopt;

    // All-digits and fits in 32 bits: classic integer-encoded IPv4.
    bool allDigits = true;
    for (const QChar c : token)
        if (!c.isDigit()) {
            allDigits = false;
            break;
        }
    if (allDigits) {
        bool ok = false;
        const quint64 value = token.toString().toULongLong(&ok);
        if (!ok || value > 0xFFFFFFFFULL)
            return std::nullopt;
        return QHostAddress(quint32(value));
    }

    QHostAddress address;
    if (address.setAddress(token.toString()))
        return address;
    return std::nullopt;
}

QString sanitizeFileName(QStringView rawName)
{
    QString name = rawName.toString();

    // Take the basename regardless of separator style; a peer may send
    // "../../etc/passwd" or "C:\\Windows\\..." to escape the download dir.
    const qsizetype lastSlash = name.lastIndexOf(u'/');
    const qsizetype lastBack = name.lastIndexOf(u'\\');
    const qsizetype cut = qMax(lastSlash, lastBack);
    if (cut >= 0)
        name = name.mid(cut + 1);

    // Drop control chars, NUL and path-significant characters.
    QString cleaned;
    cleaned.reserve(name.size());
    for (const QChar c : name) {
        const char16_t u = c.unicode();
        if (u < 0x20 || u == 0x7F)
            continue;
        if (c == u'/' || c == u'\\' || c == u':' || c == u'*' || c == u'?' || c == u'"'
            || c == u'<' || c == u'>' || c == u'|')
            continue;
        cleaned += c;
    }

    // Strip leading dots so we never write ".." or hidden dotfiles.
    while (cleaned.startsWith(u'.'))
        cleaned.remove(0, 1);

    // Windows reserved device names (defensive; these are also invalid to open).
    static const QRegularExpression reserved(
        QStringLiteral("^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\.|$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(cleaned).hasMatch())
        cleaned.prepend(u'_');

    cleaned = cleaned.trimmed();
    if (cleaned.isEmpty())
        cleaned = QStringLiteral("dcc-download");
    return cleaned.left(255);
}

QString quoteFileName(const QString &fileName)
{
    if (fileName.contains(u' '))
        return u'"' + QString(fileName).replace(u'"', u'\'') + u'"';
    return fileName;
}

// Split a DCC payload into tokens after the verb, honouring a double-quoted
// filename that may appear as the first argument (SEND/RESUME/ACCEPT).
// Returns the verb; fills `args` with the remaining tokens and, if the first
// argument was quoted, `quotedName` with its unquoted value.
static QString tokenize(QStringView params, QStringList *args, QString *quotedName)
{
    QString s = params.toString().trimmed();
    const qsizetype vs = s.indexOf(u' ');
    if (vs < 0) {
        return s.toUpper(); // verb only, no arguments
    }
    const QString verb = s.left(vs).toUpper();
    QString rest = s.mid(vs + 1).trimmed();

    if (rest.startsWith(u'"')) {
        const qsizetype end = rest.indexOf(u'"', 1);
        if (end > 0) {
            const QString name = rest.mid(1, end - 1);
            if (quotedName)
                *quotedName = name;
            *args += name;
            rest = rest.mid(end + 1).trimmed();
        }
    }
    *args += rest.split(u' ', Qt::SkipEmptyParts);
    return verb;
}

std::optional<Offer> parse(QStringView ctcpParams)
{
    QString quoted;
    QStringList args;
    const QString verb = tokenize(ctcpParams, &args, &quoted);
    if (verb.isEmpty())
        return std::nullopt;

    // Prepend the verb so the existing index math (tokens[0]=verb) holds.
    QStringList tokens;
    tokens.reserve(args.size() + 1);
    tokens += verb;
    tokens += args;
    Offer offer;

    if (verb == QLatin1String("CHAT")) {
        // DCC CHAT chat <address> <port> [token]
        if (tokens.size() < 4)
            return std::nullopt;
        offer.type = Type::Chat;
        offer.argument = tokens.at(1);
        const auto address = decodeAddress(tokens.at(2));
        if (!address)
            return std::nullopt;
        offer.address = *address;
        bool ok = false;
        const uint port = tokens.at(3).toUInt(&ok);
        if (!ok || port > 65535)
            return std::nullopt;
        offer.port = quint16(port);
        if (offer.port == 0 && tokens.size() >= 5) {
            offer.passive = true;
            offer.token = tokens.at(4).toUInt();
        }
        return offer;
    }

    if (verb == QLatin1String("SEND")) {
        // DCC SEND <filename> <address> <port> <size> [token]
        // With passive DCC, port is 0 and a token trails the size.
        if (tokens.size() < 5)
            return std::nullopt;
        offer.type = Type::Send;
        offer.argument = quoted.isEmpty() ? tokens.at(1) : quoted;
        const auto address = decodeAddress(tokens.at(2));
        if (!address)
            return std::nullopt;
        offer.address = *address;
        bool ok = false;
        const uint port = tokens.at(3).toUInt(&ok);
        if (!ok || port > 65535)
            return std::nullopt;
        offer.port = quint16(port);
        offer.fileSize = tokens.at(4).toULongLong();
        if (offer.port == 0 && tokens.size() >= 6) {
            offer.passive = true;
            offer.token = tokens.at(5).toUInt();
        }
        return offer;
    }

    if (verb == QLatin1String("RESUME") || verb == QLatin1String("ACCEPT")) {
        // DCC RESUME <filename> <port> <position> [token]
        if (tokens.size() < 4)
            return std::nullopt;
        offer.type = verb == QLatin1String("RESUME") ? Type::Resume : Type::Accept;
        offer.argument = quoted.isEmpty() ? tokens.at(1) : quoted;
        offer.port = quint16(tokens.at(2).toUInt());
        offer.position = tokens.at(3).toULongLong();
        if (offer.port == 0 && tokens.size() >= 5)
            offer.token = tokens.at(4).toUInt();
        return offer;
    }

    return std::nullopt;
}

QString buildChat(const QHostAddress &address, quint16 port)
{
    return QStringLiteral("CHAT chat %1 %2").arg(encodeAddress(address)).arg(port);
}

QString buildSend(const QString &fileName, const QHostAddress &address, quint16 port,
                  quint64 fileSize)
{
    return QStringLiteral("SEND %1 %2 %3 %4")
        .arg(quoteFileName(fileName), encodeAddress(address))
        .arg(port)
        .arg(fileSize);
}

QString buildResume(const QString &fileName, quint16 port, quint64 position)
{
    return QStringLiteral("RESUME %1 %2 %3").arg(quoteFileName(fileName)).arg(port).arg(position);
}

QString buildAccept(const QString &fileName, quint16 port, quint64 position)
{
    return QStringLiteral("ACCEPT %1 %2 %3").arg(quoteFileName(fileName)).arg(port).arg(position);
}

} // namespace ircade::dcc
