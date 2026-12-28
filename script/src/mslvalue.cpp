#include "mslvalue.h"

#include <QLocale>

#include <cmath>

namespace ircade::msl {

bool isNumeric(const QString &s)
{
    if (s.isEmpty())
        return false;
    bool ok = false;
    s.toLongLong(&ok);
    if (ok)
        return true;
    s.toDouble(&ok);
    return ok;
}

double toNumber(const QString &s)
{
    bool ok = false;
    const double v = s.toDouble(&ok);
    return ok ? v : 0.0;
}

long long toInteger(const QString &s)
{
    bool ok = false;
    const long long v = s.toLongLong(&ok);
    if (ok)
        return v;
    // Fall back through double so "3.9" -> 3 like mSL's integer coercion.
    return static_cast<long long>(toNumber(s));
}

QString formatNumber(double value, int precision)
{
    if (std::isnan(value) || std::isinf(value))
        return QStringLiteral("0");
    if (std::floor(value) == value && std::abs(value) < 1e15)
        return QString::number(static_cast<long long>(value));

    QString out = QString::number(value, 'f', precision);
    // Trim trailing zeros (and a dangling point) the way mSL does.
    if (out.contains(u'.')) {
        while (out.endsWith(u'0'))
            out.chop(1);
        if (out.endsWith(u'.'))
            out.chop(1);
    }
    return out;
}

bool toBool(const QString &s)
{
    if (s.compare(QLatin1String("$true"), Qt::CaseInsensitive) == 0)
        return true;
    if (s.compare(QLatin1String("$false"), Qt::CaseInsensitive) == 0)
        return false;
    if (isNumeric(s))
        return toNumber(s) != 0.0;
    return !s.isEmpty();
}

} // namespace ircade::msl
