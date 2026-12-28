#pragma once

#include "ctcp.h"

#include <QObject>
#include <QString>

namespace ircade {

// Desktop notifications via org.freedesktop.Notifications (D-Bus), used for
// nick highlights. Rate-limited so a highlight flood can't spam the desktop
// (security.md §6); text is stripped of control codes before display.
class Notifier : public QObject
{
    Q_OBJECT

public:
    explicit Notifier(QObject *parent = nullptr);

    bool enabled() const { return m_enabled; }
    void setEnabled(bool enabled) { m_enabled = enabled; }

    void notify(const QString &title, const QString &body);

private:
    bool m_enabled = true;
    ctcp::ReplyLimiter m_limiter{3, 10000};
};

} // namespace ircade
