#include "notifier.h"

#include "textutil.h"

#include <QDateTime>

#ifdef IRCADE_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusInterface>
#endif

namespace ircade {

Notifier::Notifier(QObject *parent) : QObject(parent) {}

void Notifier::notify(const QString &title, const QString &body)
{
    if (!m_enabled || !m_limiter.tryAcquire(QDateTime::currentMSecsSinceEpoch()))
        return;

#ifdef IRCADE_HAVE_DBUS
    QDBusInterface iface(QStringLiteral("org.freedesktop.Notifications"),
                         QStringLiteral("/org/freedesktop/Notifications"),
                         QStringLiteral("org.freedesktop.Notifications"),
                         QDBusConnection::sessionBus());
    if (!iface.isValid())
        return;

    iface.asyncCall(QStringLiteral("Notify"),
                    QStringLiteral("ircade"), // app_name
                    quint32(0),               // replaces_id
                    QStringLiteral("ircade"), // icon
                    stripFormatting(title).left(100),
                    stripFormatting(body).left(300),
                    QStringList(),            // actions
                    QVariantMap(),            // hints
                    int(5000));               // timeout ms
#else
    Q_UNUSED(title);
    Q_UNUSED(body);
#endif
}

} // namespace ircade
