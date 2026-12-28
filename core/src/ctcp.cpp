#include "ctcp.h"

namespace ircade::ctcp {

static const QChar Delim = QChar(0x01);

std::optional<Message> parse(QStringView text)
{
    if (text.size() < 2 || text.front() != Delim)
        return std::nullopt;
    text = text.sliced(1);
    if (!text.isEmpty() && text.back() == Delim)
        text.chop(1);
    if (text.isEmpty())
        return std::nullopt;

    const qsizetype sp = text.indexOf(u' ');
    Message m;
    if (sp < 0) {
        m.command = text.toString().toUpper();
    } else {
        m.command = text.first(sp).toString().toUpper();
        m.params = text.sliced(sp + 1).toString();
    }
    return m;
}

QString wrap(const QString &command, const QString &params)
{
    QString out;
    out += Delim;
    out += command;
    if (!params.isEmpty()) {
        out += u' ';
        out += params;
    }
    out += Delim;
    return out;
}

bool ReplyLimiter::tryAcquire(qint64 nowMs)
{
    if (nowMs - m_windowStart >= m_windowMs) {
        m_windowStart = nowMs;
        m_count = 0;
    }
    if (m_count >= m_max)
        return false;
    ++m_count;
    return true;
}

} // namespace ircade::ctcp
