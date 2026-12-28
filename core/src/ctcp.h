#pragma once

#include <QString>

#include <optional>

namespace ircade::ctcp {

struct Message
{
    QString command; // upper-cased, e.g. "ACTION", "VERSION"
    QString params;  // remainder, may be empty
};

// A CTCP message is a PRIVMSG/NOTICE body wrapped in \x01 delimiters.
std::optional<Message> parse(QStringView text);
QString wrap(const QString &command, const QString &params = {});

// Simple fixed-window rate limiter for CTCP auto-replies (security.md §3).
class ReplyLimiter
{
public:
    explicit ReplyLimiter(int maxReplies = 3, int windowMs = 10000)
        : m_max(maxReplies), m_windowMs(windowMs)
    {
    }
    // Returns true if a reply is allowed now (and records it).
    bool tryAcquire(qint64 nowMs);

private:
    int m_max;
    int m_windowMs;
    qint64 m_windowStart = 0;
    int m_count = 0;
};

} // namespace ircade::ctcp
