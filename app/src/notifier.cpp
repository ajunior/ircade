#include "notifier.h"

#include "textutil.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDateTime>

namespace ircade {

Notifier::Notifier(QObject *parent) : QObject(parent) {}

void Notifier::notify(const QString &title, const QString &body)
{
    if (!m_enabled || !m_limiter.tryAcquire(QDateTime::currentMSecsSinceEpoch()))
        return;

    QDBusInterface iface(QStringLiteral("org.freedesktop.Notifications"),
                         QStringLiteral("/org/freedesktop/Notifications"),
                         QStringLiteral("org.freedesktop.Notifications"),
                         QDBusConnection::sessionBus());
    if (!iface.isValid())
        return;

    iface.asyncCall(QStringLiteral("Notify"),
                    QStringLiteral("ircade"),          // app_name
                    quint32(0),                        // replaces_id
                    QStringLiteral("dialog-information"), // icon
                    stripFormatting(title).left(100),
                    stripFormatting(body).left(300),
                    QStringList(),                     // actions
                    QVariantMap(),                     // hints
                    int(5000));                        // timeout ms
}

} // namespace ircade
