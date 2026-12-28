#include "sasl.h"

namespace ircade::sasl {

QByteArray plainPayload(const QString &authcid, const QString &password, const QString &authzid)
{
    QByteArray payload = authzid.toUtf8();
    payload += '\0';
    payload += authcid.toUtf8();
    payload += '\0';
    payload += password.toUtf8();
    return payload;
}

QList<QByteArray> chunks(const QByteArray &base64Payload)
{
    QList<QByteArray> out;
    if (base64Payload.isEmpty())
        return {QByteArrayLiteral("+")};

    for (qsizetype pos = 0; pos < base64Payload.size(); pos += 400)
        out.append(base64Payload.mid(pos, 400));
    if (out.last().size() == 400)
        out.append(QByteArrayLiteral("+"));
    return out;
}

} // namespace ircade::sasl
