#include "ircmessage.h"

namespace ircade {

bool IrcMessage::isNumeric() const
{
    return command.size() == 3 && command.at(0).isDigit() && command.at(1).isDigit()
        && command.at(2).isDigit();
}

QString IrcMessage::nick() const
{
    qsizetype end = prefix.indexOf(u'!');
    if (end < 0)
        end = prefix.indexOf(u'@');
    return end < 0 ? prefix : prefix.left(end);
}

QString IrcMessage::user() const
{
    const qsizetype bang = prefix.indexOf(u'!');
    if (bang < 0)
        return {};
    const qsizetype at = prefix.indexOf(u'@', bang + 1);
    return at < 0 ? prefix.mid(bang + 1) : prefix.mid(bang + 1, at - bang - 1);
}

QString IrcMessage::host() const
{
    const qsizetype at = prefix.indexOf(u'@');
    return at < 0 ? QString() : prefix.mid(at + 1);
}

QString IrcMessage::unescapeTagValue(QByteArrayView value)
{
    QByteArray out;
    out.reserve(value.size());
    for (qsizetype i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if (c != '\\') {
            out += c;
            continue;
        }
        if (++i >= value.size())
            break; // lone trailing backslash: dropped
        switch (value[i]) {
        case ':': out += ';'; break;
        case 's': out += ' '; break;
        case '\\': out += '\\'; break;
        case 'r': out += '\r'; break;
        case 'n': out += '\n'; break;
        default: out += value[i]; break; // invalid escape: drop the backslash
        }
    }
    return QString::fromUtf8(out);
}

QByteArray IrcMessage::escapeTagValue(QStringView value)
{
    const QByteArray utf8 = value.toUtf8();
    QByteArray out;
    out.reserve(utf8.size());
    for (const char c : utf8) {
        switch (c) {
        case ';': out += "\\:"; break;
        case ' ': out += "\\s"; break;
        case '\\': out += "\\\\"; break;
        case '\r': out += "\\r"; break;
        case '\n': out += "\\n"; break;
        case '\0': break; // never emit NUL
        default: out += c; break;
        }
    }
    return out;
}

QByteArray IrcMessage::truncateUtf8(QByteArray bytes, qsizetype maxBytes)
{
    if (bytes.size() <= maxBytes)
        return bytes;
    qsizetype cut = maxBytes;
    while (cut > 0 && (static_cast<unsigned char>(bytes.at(cut)) & 0xC0) == 0x80)
        --cut; // don't split a multi-byte sequence
    bytes.truncate(cut);
    return bytes;
}

IrcMessage IrcMessage::parse(QByteArrayView line)
{
    IrcMessage msg;

    while (line.endsWith('\r') || line.endsWith('\n'))
        line.chop(1);
    if (line.isEmpty())
        return msg;

    qsizetype pos = 0;
    const auto skipSpaces = [&] {
        while (pos < line.size() && line[pos] == ' ')
            ++pos;
    };

    // @tags
    if (line[pos] == '@') {
        const qsizetype sp = line.indexOf(' ', pos);
        if (sp < 0)
            return msg;
        QByteArrayView tagsPart = line.sliced(pos + 1, sp - pos - 1);
        if (tagsPart.size() > MaxTagBytes - 2)
            tagsPart = tagsPart.first(MaxTagBytes - 2);
        qsizetype start = 0;
        while (start <= tagsPart.size()) {
            qsizetype end = tagsPart.indexOf(';', start);
            if (end < 0)
                end = tagsPart.size();
            const QByteArrayView tag = tagsPart.sliced(start, end - start);
            if (!tag.isEmpty()) {
                const qsizetype eq = tag.indexOf('=');
                const QByteArrayView key = eq < 0 ? tag : tag.first(eq);
                const QByteArrayView val = eq < 0 ? QByteArrayView() : tag.sliced(eq + 1);
                if (!key.isEmpty())
                    msg.tags.insert(QString::fromUtf8(key), unescapeTagValue(val));
            }
            start = end + 1;
        }
        pos = sp + 1;
        skipSpaces();
    }

    // :prefix
    if (pos < line.size() && line[pos] == ':') {
        const qsizetype sp = line.indexOf(' ', pos);
        if (sp < 0)
            return msg; // prefix with no command
        msg.prefix = QString::fromUtf8(line.sliced(pos + 1, sp - pos - 1));
        pos = sp + 1;
        skipSpaces();
    }

    // command
    if (pos >= line.size())
        return msg;
    {
        qsizetype sp = line.indexOf(' ', pos);
        if (sp < 0)
            sp = line.size();
        msg.command = QString::fromUtf8(line.sliced(pos, sp - pos)).toUpper();
        pos = sp;
        skipSpaces();
    }

    // params
    while (pos < line.size()) {
        if (line[pos] == ':') {
            msg.params.append(QString::fromUtf8(line.sliced(pos + 1)));
            break;
        }
        qsizetype sp = line.indexOf(' ', pos);
        if (sp < 0)
            sp = line.size();
        msg.params.append(QString::fromUtf8(line.sliced(pos, sp - pos)));
        pos = sp;
        skipSpaces();
    }

    return msg;
}

// Strip bytes that would break line framing. Spaces are additionally stripped
// from fields that are not the trailing parameter.
static QByteArray sanitizeField(QStringView field, bool allowSpaces)
{
    QByteArray out;
    const QByteArray utf8 = field.toUtf8();
    out.reserve(utf8.size());
    for (const char c : utf8) {
        if (c == '\r' || c == '\n' || c == '\0')
            continue;
        if (c == ' ' && !allowSpaces)
            continue;
        out += c;
    }
    return out;
}

QByteArray IrcMessage::serialized() const
{
    QByteArray out;

    if (!tags.isEmpty()) {
        out += '@';
        bool first = true;
        for (auto it = tags.cbegin(); it != tags.cend(); ++it) {
            if (!first)
                out += ';';
            first = false;
            out += sanitizeField(it.key(), false);
            if (!it.value().isEmpty()) {
                out += '=';
                out += escapeTagValue(it.value());
            }
        }
        if (out.size() > MaxTagBytes - 1)
            out = truncateUtf8(out, MaxTagBytes - 1);
        out += ' ';
    }

    QByteArray body = sanitizeField(command, false);
    for (qsizetype i = 0; i < params.size(); ++i) {
        const bool last = i == params.size() - 1;
        const QByteArray p = sanitizeField(params.at(i), last);
        if (last && (forceTrailing || p.isEmpty() || p.contains(' ') || p.startsWith(':'))) {
            body += " :";
            body += p;
        } else {
            body += ' ';
            body += p;
        }
    }
    body = truncateUtf8(body, MaxBodyBytes - 2);

    out += body;
    out += "\r\n";
    return out;
}

} // namespace ircade
