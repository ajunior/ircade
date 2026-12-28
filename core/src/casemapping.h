#pragma once

#include <QString>
#include <QStringView>

namespace ircade {

// IRC nick/channel case folding per the server's CASEMAPPING (RPL_ISUPPORT).
enum class CaseMapping {
    Ascii,         // a-z only
    Rfc1459,       // plus []\~ -> {}|^  (historic scandinavian mapping)
    StrictRfc1459, // plus []\  -> {}|
};

QString foldCase(QStringView s, CaseMapping cm);
bool sameCaseFolded(QStringView a, QStringView b, CaseMapping cm);
CaseMapping caseMappingFromToken(QStringView token); // "ascii", "rfc1459", ...

} // namespace ircade
