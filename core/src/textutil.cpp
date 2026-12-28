#include "textutil.h"

namespace ircade {

QString stripFormatting(QStringView text)
{
    QString out;
    out.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char16_t c = text.at(i).unicode();
        if (c == 0x03) { // colour: \x03[fg[,bg]] with 1-2 digits each
            qsizetype digits = 0;
            while (digits < 2 && i + 1 < text.size() && text.at(i + 1).isDigit()) {
                ++i;
                ++digits;
            }
            if (digits > 0 && i + 2 < text.size() && text.at(i + 1) == u','
                && text.at(i + 2).isDigit()) {
                i += 2;
                digits = 1;
                while (digits < 2 && i + 1 < text.size() && text.at(i + 1).isDigit()) {
                    ++i;
                    ++digits;
                }
            }
            continue;
        }
        if (c < 0x20 && c != u'\t')
            continue; // all other control chars (incl. \x02 \x0F \x16 \x1D \x1E \x1F, ESC)
        out += text.at(i);
    }
    return out;
}

// The mIRC formatting codes IrcTextView understands and must be preserved.
static bool isFormattingCode(char16_t c)
{
    switch (c) {
    case 0x02: // bold
    case 0x03: // colour
    case 0x04: // hex colour
    case 0x0F: // reset / plain
    case 0x11: // monospace
    case 0x16: // reverse
    case 0x1D: // italic
    case 0x1E: // strikethrough
    case 0x1F: // underline
        return true;
    default:
        return false;
    }
}

bool wildcardMatch(QStringView pattern, QStringView text)
{
    const auto foldEq = [](QChar a, QChar b) {
        return a.toCaseFolded() == b.toCaseFolded();
    };
    qsizetype p = 0, s = 0;
    qsizetype star = -1, mark = 0;
    while (s < text.size()) {
        if (p < pattern.size() && (pattern.at(p) == u'?' || foldEq(pattern.at(p), text.at(s)))) {
            ++p;
            ++s;
        } else if (p < pattern.size() && pattern.at(p) == u'*') {
            star = p++;   // remember the star position and where we tried to skip
            mark = s;
        } else if (star >= 0) {
            p = star + 1; // backtrack: let the last star swallow one more char
            s = ++mark;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern.at(p) == u'*')
        ++p;
    return p == pattern.size();
}

QString sanitizeForDisplay(QStringView text)
{
    QString out;
    out.reserve(text.size());
    for (const QChar qc : text) {
        const char16_t c = qc.unicode();
        if (c == u'\t' || isFormattingCode(c)) {
            out += qc;
        } else if (c < 0x20 || c == 0x7F || (c >= 0x80 && c <= 0x9F)) {
            continue; // C0/DEL/C1 controls: ESC, CSI, and everything terminal-dangerous
        } else {
            out += qc;
        }
    }
    return out;
}

} // namespace ircade
