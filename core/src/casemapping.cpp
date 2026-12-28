#include "casemapping.h"

namespace ircade {

QString foldCase(QStringView s, CaseMapping cm)
{
    QString out;
    out.reserve(s.size());
    for (const QChar qc : s) {
        const char16_t c = qc.unicode();
        if (c >= u'A' && c <= u'Z') {
            out += QChar(char16_t(c + 32));
        } else if (cm != CaseMapping::Ascii && c == u'[') {
            out += u'{';
        } else if (cm != CaseMapping::Ascii && c == u']') {
            out += u'}';
        } else if (cm != CaseMapping::Ascii && c == u'\\') {
            out += u'|';
        } else if (cm == CaseMapping::Rfc1459 && c == u'~') {
            out += u'^';
        } else {
            out += qc;
        }
    }
    return out;
}

bool sameCaseFolded(QStringView a, QStringView b, CaseMapping cm)
{
    return a.size() == b.size() && foldCase(a, cm) == foldCase(b, cm);
}

CaseMapping caseMappingFromToken(QStringView token)
{
    if (token.compare(u"ascii", Qt::CaseInsensitive) == 0)
        return CaseMapping::Ascii;
    if (token.compare(u"strict-rfc1459", Qt::CaseInsensitive) == 0)
        return CaseMapping::StrictRfc1459;
    return CaseMapping::Rfc1459; // protocol default
}

} // namespace ircade
