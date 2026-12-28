#pragma once

#include <QString>
#include <QStringView>

namespace ircade {

// Remove mIRC formatting codes (bold/color/underline/italic/reverse/reset,
// including \x03 colour digits) and all other C0 control characters. Used for
// logs and desktop notifications where raw codes must never leak
// (security.md §2).
QString stripFormatting(QStringView text);

// Sanitize received text for on-screen display: KEEP the mIRC formatting codes
// IrcTextView renders, but drop every other control character — C0 controls,
// DEL, and the C1 range including ESC (0x1B) and CSI (0x9B) — so a nick, topic
// or message can never inject a terminal escape sequence or corrupt the UI
// (security.md §2). Tab is preserved.
QString sanitizeForDisplay(QStringView text);

// Case-insensitive wildcard match with '*' (any run, including empty) and '?'
// (one character). Uses a linear two-pointer algorithm with star-backtracking,
// so it is O(pattern × text) worst case and immune to the catastrophic
// backtracking a naive regex translation suffers on inputs like "*a*a*a*b"
// (security.md §6).
bool wildcardMatch(QStringView pattern, QStringView text);

} // namespace ircade
