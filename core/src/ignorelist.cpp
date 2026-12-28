#include "ignorelist.h"

#include "textutil.h"

namespace ircade {

QString IgnoreList::normalize(const QString &mask)
{
    QString m = mask.trimmed();
    if (m.isEmpty())
        return m;
    if (!m.contains(u'!') && !m.contains(u'@'))
        m += QStringLiteral("!*@*");
    return m;
}

bool IgnoreList::add(const QString &mask)
{
    const QString normalized = normalize(mask);
    if (normalized.isEmpty())
        return false;
    for (const QString &existing : std::as_const(m_masks))
        if (existing.compare(normalized, Qt::CaseInsensitive) == 0)
            return false;
    m_masks.append(normalized);
    return true;
}

bool IgnoreList::remove(const QString &mask)
{
    const QString normalized = normalize(mask);
    for (qsizetype i = 0; i < m_masks.size(); ++i) {
        if (m_masks.at(i).compare(normalized, Qt::CaseInsensitive) == 0) {
            m_masks.removeAt(i);
            return true;
        }
    }
    return false;
}

void IgnoreList::setMasks(const QStringList &masks)
{
    m_masks.clear();
    for (const QString &mask : masks)
        add(mask);
}

bool IgnoreList::matches(const QString &prefix) const
{
    if (prefix.isEmpty())
        return false;
    for (const QString &mask : m_masks)
        if (wildcardMatch(mask, prefix))
            return true;
    return false;
}

} // namespace ircade
