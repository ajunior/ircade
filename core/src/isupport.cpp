#include "isupport.h"

namespace ircade {

void Isupport::clear()
{
    *this = Isupport();
}

// ISUPPORT values may contain "\xHH" hex escapes (e.g. \x20 for space).
static QString unescapeValue(const QString &raw)
{
    if (!raw.contains(QLatin1String("\\x")))
        return raw;
    QString out;
    out.reserve(raw.size());
    for (qsizetype i = 0; i < raw.size(); ++i) {
        if (raw.at(i) == u'\\' && i + 3 < raw.size() && raw.at(i + 1) == u'x') {
            bool ok = false;
            const int code = raw.mid(i + 2, 2).toInt(&ok, 16);
            if (ok) {
                out += QChar(code);
                i += 3;
                continue;
            }
        }
        out += raw.at(i);
    }
    return out;
}

void Isupport::applyTokens(const QStringList &tokens)
{
    for (const QString &token : tokens) {
        if (token.isEmpty())
            continue;
        if (token.startsWith(u'-')) {
            const QString key = token.mid(1).toUpper();
            m_tokens.remove(key);
            resetDerived(key);
            continue;
        }
        const qsizetype eq = token.indexOf(u'=');
        const QString key = (eq < 0 ? token : token.left(eq)).toUpper();
        const QString val = eq < 0 ? QString() : unescapeValue(token.mid(eq + 1));
        m_tokens.insert(key, val);
        applyDerived(key, val);
    }
}

void Isupport::applyDerived(const QString &key, const QString &val)
{
    if (key == QLatin1String("CASEMAPPING")) {
        m_caseMapping = caseMappingFromToken(val);
    } else if (key == QLatin1String("CHANTYPES")) {
        m_chanTypes = val; // may legitimately be empty (no channels)
    } else if (key == QLatin1String("PREFIX")) {
        // "(modes)chars"; an empty value means no status prefixes at all.
        m_prefixModes.clear();
        m_prefixChars.clear();
        const qsizetype close = val.indexOf(u')');
        if (val.startsWith(u'(') && close > 0) {
            const QString modes = val.mid(1, close - 1);
            const QString chars = val.mid(close + 1);
            if (modes.size() == chars.size()) {
                m_prefixModes = modes;
                m_prefixChars = chars;
            }
        }
    } else if (key == QLatin1String("CHANMODES")) {
        const QStringList groups = val.split(u',');
        ChanModes cm;
        cm.listModes = groups.value(0);
        cm.paramModes = groups.value(1);
        cm.setParamModes = groups.value(2);
        cm.flagModes = groups.value(3);
        m_chanModes = cm;
    }
}

void Isupport::resetDerived(const QString &key)
{
    if (key == QLatin1String("CASEMAPPING"))
        m_caseMapping = CaseMapping::Rfc1459;
    else if (key == QLatin1String("CHANTYPES"))
        m_chanTypes = QStringLiteral("#&");
    else if (key == QLatin1String("PREFIX")) {
        m_prefixModes = QStringLiteral("ov");
        m_prefixChars = QStringLiteral("@+");
    } else if (key == QLatin1String("CHANMODES"))
        m_chanModes = ChanModes();
}

QString Isupport::value(const QString &key, const QString &fallback) const
{
    const auto it = m_tokens.constFind(key.toUpper());
    return it == m_tokens.cend() ? fallback : it.value();
}

int Isupport::intValue(const QString &key, int fallback) const
{
    bool ok = false;
    const int v = value(key).toInt(&ok);
    return ok ? v : fallback;
}

bool Isupport::isChannel(QStringView name) const
{
    return !name.isEmpty() && m_chanTypes.contains(name.at(0));
}

QChar Isupport::prefixForMode(QChar mode) const
{
    const qsizetype i = m_prefixModes.indexOf(mode);
    return i < 0 ? QChar() : m_prefixChars.at(i);
}

QChar Isupport::modeForPrefix(QChar prefixChar) const
{
    const qsizetype i = m_prefixChars.indexOf(prefixChar);
    return i < 0 ? QChar() : m_prefixModes.at(i);
}

} // namespace ircade
