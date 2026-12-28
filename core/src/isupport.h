#pragma once

#include "casemapping.h"

#include <QHash>
#include <QString>
#include <QStringList>

namespace ircade {

// Server feature advertisement from RPL_ISUPPORT (005). All channel/nick logic
// must go through this — no hardcoded assumptions about prefixes or modes.
class Isupport
{
public:
    struct ChanModes
    {
        QString listModes = QStringLiteral("beI");   // type A: always a param (list)
        QString paramModes = QStringLiteral("k");    // type B: always a param
        QString setParamModes = QStringLiteral("l"); // type C: param only when set
        QString flagModes = QStringLiteral("imnpst"); // type D: never a param
    };

    void clear();
    void applyTokens(const QStringList &tokens); // 005 params minus nick and trailing text

    QString value(const QString &key, const QString &fallback = {}) const;
    int intValue(const QString &key, int fallback) const;
    bool has(const QString &key) const { return m_tokens.contains(key); }

    CaseMapping caseMapping() const { return m_caseMapping; }
    QString chanTypes() const { return m_chanTypes; }
    bool isChannel(QStringView name) const;

    // PREFIX=(ov)@+  — modes and status chars in rank order, highest first.
    QString prefixModes() const { return m_prefixModes; }
    QString prefixChars() const { return m_prefixChars; }
    QChar prefixForMode(QChar mode) const;
    QChar modeForPrefix(QChar prefixChar) const;
    bool isPrefixChar(QChar c) const { return m_prefixChars.contains(c); }
    // Lower rank = more privileged; -1 if not a status char.
    int prefixRank(QChar prefixChar) const { return int(m_prefixChars.indexOf(prefixChar)); }

    ChanModes chanModes() const { return m_chanModes; }

    QString network() const { return value(QStringLiteral("NETWORK")); }

    QString fold(QStringView s) const { return foldCase(s, m_caseMapping); }
    bool same(QStringView a, QStringView b) const { return sameCaseFolded(a, b, m_caseMapping); }

private:
    void applyDerived(const QString &key, const QString &val);
    void resetDerived(const QString &key);

    QHash<QString, QString> m_tokens;
    CaseMapping m_caseMapping = CaseMapping::Rfc1459;
    QString m_chanTypes = QStringLiteral("#&");
    QString m_prefixModes = QStringLiteral("ov");
    QString m_prefixChars = QStringLiteral("@+");
    ChanModes m_chanModes;
};

} // namespace ircade
