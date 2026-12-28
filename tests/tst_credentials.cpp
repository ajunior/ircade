#include "configstore.h"
#include "credentialstore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ircade;

// In-memory backend so credential logic is tested without touching a real keyring.
class MemoryBackend : public CredentialStore::Backend
{
public:
    bool up = true;
    QHash<QString, QString> store_;

    bool available() const override { return up; }
    bool store(const QString &k, const QString &s) override
    {
        if (!up)
            return false;
        store_.insert(k, s);
        return true;
    }
    QString lookup(const QString &k) const override { return store_.value(k); }
    void erase(const QString &k) override { store_.remove(k); }
};

class TestCredentials : public QObject
{
    Q_OBJECT

private slots:
    void backendRoundTrip()
    {
        auto mem = std::make_unique<MemoryBackend>();
        MemoryBackend *raw = mem.get();
        CredentialStore creds(std::move(mem));
        QVERIFY(creds.available());
        QVERIFY(creds.store("sasl:libera", "hunter2"));
        QCOMPARE(creds.lookup("sasl:libera"), QString("hunter2"));
        creds.erase("sasl:libera");
        QVERIFY(creds.lookup("sasl:libera").isEmpty());
        Q_UNUSED(raw);
    }

    void unavailableBackendIsNoOp()
    {
        auto mem = std::make_unique<MemoryBackend>();
        mem->up = false;
        CredentialStore creds(std::move(mem));
        QVERIFY(!creds.available());
        QVERIFY(!creds.store("k", "v"));
        QVERIFY(creds.lookup("k").isEmpty());
    }

    // With a working keychain, the SASL password must not be written to the JSON.
    void passwordMovesOutOfConfigFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("net.json"));
        auto mem = std::make_unique<MemoryBackend>();
        MemoryBackend *raw = mem.get();
        CredentialStore creds(std::move(mem));

        {
            ConfigStore store(path, &creds);
            store.upsertNetwork({{"name", "libera"},
                                 {"host", "irc.libera.chat"},
                                 {"nick", "me"},
                                 {"saslUser", "me"},
                                 {"saslPassword", "s3cret"}});
        }

        const QByteArray fileText = [&] {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        }();
        QVERIFY2(!fileText.contains("s3cret"), "password leaked into the config file");
        QVERIFY(fileText.contains("saslInKeychain"));
        QCOMPARE(raw->store_.value("sasl:libera"), QString("s3cret"));

        // Reloading resolves the password from the keychain for connecting…
        ConfigStore reopened(path, &creds);
        const Network::Config cfg = reopened.configForConnect("libera");
        QCOMPARE(cfg.connection.saslPassword, QString("s3cret"));
        // …but the QML-facing list never carries it.
        const QVariantMap shown = reopened.savedNetworks().first().toMap();
        QVERIFY(!shown.contains("saslPassword"));
        QCOMPARE(reopened.secretStorage(shown), ConfigStore::Storage::Keychain);
    }

    // Without a keychain, behaviour falls back to the (0600) file.
    void fallsBackToFileWhenNoKeychain()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("net.json"));
        auto mem = std::make_unique<MemoryBackend>();
        mem->up = false; // no keyring
        CredentialStore creds(std::move(mem));

        ConfigStore store(path, &creds);
        store.upsertNetwork({{"name", "n"},
                             {"host", "h"},
                             {"nick", "me"},
                             {"saslPassword", "fallback"}});

        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray text = f.readAll();
        QVERIFY(text.contains("fallback")); // stored in file as documented fallback
        QCOMPARE(store.configForConnect("n").connection.saslPassword, QString("fallback"));
        QCOMPARE(store.secretStorage(store.networkByName("n")), ConfigStore::Storage::File);
    }

    void removingNetworkErasesSecret()
    {
        QTemporaryDir dir;
        auto mem = std::make_unique<MemoryBackend>();
        MemoryBackend *raw = mem.get();
        CredentialStore creds(std::move(mem));
        ConfigStore store(dir.filePath(QStringLiteral("n.json")), &creds);

        store.upsertNetwork({{"name", "x"}, {"host", "h"}, {"saslPassword", "p"}});
        QVERIFY(!raw->store_.value("sasl:x").isEmpty());
        store.removeNetwork("x");
        QVERIFY(raw->store_.value("sasl:x").isEmpty()); // secret cleaned up too
    }
};

QTEST_GUILESS_MAIN(TestCredentials)
#include "tst_credentials.moc"
