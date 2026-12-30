#pragma once

#include "credentialstore.h"
#include "network.h"

#include <QVariantList>

namespace ircade {

// Saved network list, persisted as JSON in the per-user config directory with
// owner-only permissions. When a CredentialStore is supplied and available,
// SASL passwords are moved out of the file into the OS secret service and the
// file keeps only a `saslInKeychain` flag (security.md §4/§10); otherwise the
// password stays in the 0600 file as a documented fallback.
//
// The QML-facing savedNetworks() never contains secrets. A password is resolved
// only by configForConnect(), used at connection time.
class ConfigStore
{
public:
    // creds is non-owning and may be null (file-only, e.g. in tests).
    explicit ConfigStore(const QString &overridePath = {}, CredentialStore *creds = nullptr);

    QVariantList savedNetworks() const { return m_networks; } // never carries secrets
    void upsertNetwork(const QVariantMap &entry); // keyed by "name"
    void removeNetwork(const QString &name);
    QVariantMap networkByName(const QString &name) const; // without secret

    // Build a connection config, resolving the SASL password from the keychain
    // (or the file fallback). Secrets live only in the returned value.
    Network::Config configForConnect(const QString &name) const;

    // Where the SASL secret for `name` is kept, for UI messaging.
    enum class Storage { None, Keychain, File };
    Storage secretStorage(const QVariantMap &entry) const;

    // App-wide settings (logging, notifications, highlight words, ...).
    QVariantMap settings() const { return m_settings; }
    void setSetting(const QString &key, const QVariant &value);

    static Network::Config toNetworkConfig(const QVariantMap &entry);

private:
    void load();
    void save() const;
    static QString secretKey(const QString &networkName)
    {
        return QStringLiteral("sasl:") + networkName;
    }

    QString m_path;
    CredentialStore *m_creds = nullptr;
    QVariantList m_networks;
    QVariantMap m_settings;
};

} // namespace ircade
