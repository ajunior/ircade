#include "sasl.h"

#include <QTest>

using namespace ircade;

class TestSasl : public QObject
{
    Q_OBJECT

private slots:
    void plainKnownVector()
    {
        // Vector from the IRCv3 SASL examples (jilles / sesame).
        const QByteArray payload = sasl::plainPayload("jilles", "sesame");
        QCOMPARE(payload.toBase64(), QByteArray("AGppbGxlcwBzZXNhbWU="));
    }

    void plainWithAuthzid()
    {
        QCOMPARE(sasl::plainPayload("user", "pass", "admin"),
                 QByteArray("admin\0user\0pass", 15));
    }

    void chunking()
    {
        QCOMPARE(sasl::chunks({}), QList<QByteArray>{"+"});

        const QByteArray small(399, 'a');
        QCOMPARE(sasl::chunks(small), QList<QByteArray>{small});

        const QByteArray exact(400, 'b');
        QCOMPARE(sasl::chunks(exact), (QList<QByteArray>{exact, "+"}));

        const QByteArray big(801, 'c');
        const auto parts = sasl::chunks(big);
        QCOMPARE(parts.size(), 3);
        QCOMPARE(parts[0].size(), 400);
        QCOMPARE(parts[1].size(), 400);
        QCOMPARE(parts[2].size(), 1);
    }
};

QTEST_GUILESS_MAIN(TestSasl)
#include "tst_sasl.moc"
