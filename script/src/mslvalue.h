#pragma once

#include <QString>

namespace ircade::msl {

// In mSL every value is a string; numbers and booleans are interpretations of
// string content. These helpers centralise those coercions.

// True if the whole string parses as an integer or decimal number.
bool isNumeric(const QString &s);

// Numeric value for math/comparison; non-numeric text counts as 0 (mSL rule).
double toNumber(const QString &s);
long long toInteger(const QString &s);

// Format a double the way mSL does: integral results print without a decimal
// point, fractional results keep up to the requested precision, trimmed.
QString formatNumber(double value, int precision = 6);

// mSL truthiness: "$true"/"$false", non-zero numbers, non-empty text.
bool toBool(const QString &s);

} // namespace ircade::msl
