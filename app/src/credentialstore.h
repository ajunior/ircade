#pragma once

#include <QString>

#include <memory>

namespace ircade {

// Stores secrets (SASL / server passwords) in the OS secret service instead of
// a plaintext config file (security.md §4). The backend is pluggable so tests
// can run against an in-memory store; production uses the Secret Service via
// `secret-tool` (the same keyring libsecret/QtKeychain use on Linux).
//
// Secrets are passed to the backend on stdin, never on a command line, and all
// subprocess arguments are passed as a list (no shell), per security.md §7.
class CredentialStore
{
public:
    struct Backend
    {
        virtual ~Backend() = default;
        virtual bool available() const = 0;
        virtual bool store(const QString &key, const QString &secret) = 0;
        virtual QString lookup(const QString &key) const = 0;
        virtual void erase(const QString &key) = 0;
    };

    CredentialStore();                                   // Secret Service backend
    explicit CredentialStore(std::unique_ptr<Backend>);  // injected (tests)

    // True if a working secret store is present. When false, callers should
    // fall back to the (0600) config file and tell the user.
    bool available() const;

    bool store(const QString &key, const QString &secret);
    QString lookup(const QString &key) const;
    void erase(const QString &key);

    // Backend that shells out to `secret-tool` (Secret Service). Public so the
    // availability probe can be reused, but normally accessed via the default ctor.
    static std::unique_ptr<Backend> makeSecretToolBackend();

private:
    std::unique_ptr<Backend> m_backend;
};

} // namespace ircade
