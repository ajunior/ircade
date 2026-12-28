#include "credentialstore.h"

#include <QProcess>
#include <QStandardPaths>

namespace ircade {

namespace {

// Attribute pair identifying our items in the Secret Service: service=ircade,
// key=<caller key>. The secret value itself never appears in the argument list.
class SecretToolBackend : public CredentialStore::Backend
{
public:
    bool available() const override
    {
        return !QStandardPaths::findExecutable(QStringLiteral("secret-tool")).isEmpty();
    }

    bool store(const QString &key, const QString &secret) override
    {
        QProcess p;
        p.start(QStringLiteral("secret-tool"),
                {QStringLiteral("store"), QStringLiteral("--label=ircade"),
                 QStringLiteral("service"), QStringLiteral("ircade"),
                 QStringLiteral("key"), key});
        if (!p.waitForStarted(3000))
            return false;
        p.write(secret.toUtf8()); // secret on stdin, not argv
        p.closeWriteChannel();
        if (!p.waitForFinished(5000)) {
            p.kill();
            return false;
        }
        return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    }

    QString lookup(const QString &key) const override
    {
        QProcess p;
        p.start(QStringLiteral("secret-tool"),
                {QStringLiteral("lookup"), QStringLiteral("service"), QStringLiteral("ircade"),
                 QStringLiteral("key"), key});
        if (!p.waitForFinished(5000)) {
            p.kill();
            return {};
        }
        if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
            return {}; // not found
        // secret-tool prints the secret verbatim with no trailing newline.
        return QString::fromUtf8(p.readAllStandardOutput());
    }

    void erase(const QString &key) override
    {
        QProcess p;
        p.start(QStringLiteral("secret-tool"),
                {QStringLiteral("clear"), QStringLiteral("service"), QStringLiteral("ircade"),
                 QStringLiteral("key"), key});
        p.waitForFinished(5000);
    }
};

} // namespace

std::unique_ptr<CredentialStore::Backend> CredentialStore::makeSecretToolBackend()
{
    return std::make_unique<SecretToolBackend>();
}

CredentialStore::CredentialStore() : m_backend(makeSecretToolBackend()) {}

CredentialStore::CredentialStore(std::unique_ptr<Backend> backend)
    : m_backend(std::move(backend))
{
}

bool CredentialStore::available() const
{
    return m_backend && m_backend->available();
}

bool CredentialStore::store(const QString &key, const QString &secret)
{
    return available() && m_backend->store(key, secret);
}

QString CredentialStore::lookup(const QString &key) const
{
    return available() ? m_backend->lookup(key) : QString();
}

void CredentialStore::erase(const QString &key)
{
    if (available())
        m_backend->erase(key);
}

} // namespace ircade
