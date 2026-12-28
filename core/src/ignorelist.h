#pragma once

#include <QStringList>

namespace ircade {

// mIRC-style ignore list: wildcard hostmasks ("*!*@bad.host", "spammer!*@*").
// A bare word with no ! or @ is shorthand for "word!*@*". Matching uses the
// linear wildcard matcher (textutil), so a broad user mask can't be turned into
// a ReDoS by an attacker-crafted hostmask (security.md §6).
class IgnoreList
{
public:
    QStringList masks() const { return m_masks; }
    bool add(const QString &mask);    // false if already present
    bool remove(const QString &mask); // false if not found
    void setMasks(const QStringList &masks);
    bool isEmpty() const { return m_masks.isEmpty(); }

    // prefix is the full source, "nick!user@host".
    bool matches(const QString &prefix) const;

    static QString normalize(const QString &mask);

private:
    QStringList m_masks;
};

} // namespace ircade
