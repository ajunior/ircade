#include "configstore.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace ircade {

ConfigStore::ConfigStore(const QString &overridePath, CredentialStore *creds) : m_creds(creds)
{
    if (!overridePath.isEmpty()) {
        m_path = overridePath;
    } else {
        const QString dir =
            QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
        QDir().mkpath(dir);
        m_path = dir + QStringLiteral("/networks.json");
    }
    load();
}

void ConfigStore::load()
{
    QFile file(m_path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    m_networks.clear();
    m_settings.clear();
    if (doc.isArray()) { // legacy schema: bare network array
        for (const QJsonValue &v : doc.array())
            m_networks.append(v.toObject().toVariantMap());
        return;
    }
    const QJsonObject root = doc.object();
    for (const QJsonValue &v : root.value(QLatin1String("networks")).toArray())
        m_networks.append(v.toObject().toVariantMap());
    m_settings = root.value(QLatin1String("settings")).toObject().toVariantMap();
}

void ConfigStore::save() const
{
    QJsonArray array;
    for (const QVariant &entry : m_networks)
        array.append(QJsonObject::fromVariantMap(entry.toMap()));
    QJsonObject root;
    root.insert(QStringLiteral("networks"), array);
    root.insert(QStringLiteral("settings"), QJsonObject::fromVariantMap(m_settings));

    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
    // Owner-only: the file can contain credentials (security.md §10).
    QFile::setPermissions(m_path, QFile::ReadOwner | QFile::WriteOwner);
}

void ConfigStore::setSetting(const QString &key, const QVariant &value)
{
    m_settings.insert(key, value);
    save();
}

void ConfigStore::upsertNetwork(const QVariantMap &entry)
{
    const QString name = entry.value(QStringLiteral("name")).toString();
    QVariantMap stored = entry;

    // Move any SASL password into the keychain when one is available, so it
    // never lands in the JSON file. On failure, fall back to the 0600 file.
    const QString password = stored.value(QStringLiteral("saslPassword")).toString();
    if (!password.isEmpty() && m_creds && m_creds->available()
        && m_creds->store(secretKey(name), password)) {
        stored.remove(QStringLiteral("saslPassword"));
        stored.insert(QStringLiteral("saslInKeychain"), true);
    } else {
        stored.remove(QStringLiteral("saslInKeychain"));
    }

    for (auto &existing : m_networks) {
        if (existing.toMap().value(QStringLiteral("name")).toString() == name) {
            existing = stored;
            save();
            return;
        }
    }
    m_networks.append(stored);
    save();
}

void ConfigStore::removeNetwork(const QString &name)
{
    for (qsizetype i = 0; i < m_networks.size(); ++i) {
        if (m_networks.at(i).toMap().value(QStringLiteral("name")).toString() == name) {
            if (m_creds && m_networks.at(i).toMap().value(QStringLiteral("saslInKeychain")).toBool())
                m_creds->erase(secretKey(name));
            m_networks.removeAt(i);
            save();
            return;
        }
    }
}

Network::Config ConfigStore::configForConnect(const QString &name) const
{
    QVariantMap entry = networkByName(name);
    if (entry.value(QStringLiteral("saslInKeychain")).toBool() && m_creds)
        entry.insert(QStringLiteral("saslPassword"), m_creds->lookup(secretKey(name)));
    return toNetworkConfig(entry);
}

ConfigStore::Storage ConfigStore::secretStorage(const QVariantMap &entry) const
{
    if (entry.value(QStringLiteral("saslInKeychain")).toBool())
        return Storage::Keychain;
    if (!entry.value(QStringLiteral("saslPassword")).toString().isEmpty())
        return Storage::File;
    return Storage::None;
}

QVariantMap ConfigStore::networkByName(const QString &name) const
{
    for (const QVariant &entry : m_networks)
        if (entry.toMap().value(QStringLiteral("name")).toString() == name)
            return entry.toMap();
    return {};
}

Network::Config ConfigStore::toNetworkConfig(const QVariantMap &entry)
{
    Network::Config cfg;
    cfg.name = entry.value(QStringLiteral("name")).toString();
    cfg.connection.host = entry.value(QStringLiteral("host")).toString();
    cfg.connection.port =
        quint16(entry.value(QStringLiteral("port"), 6697).toUInt());
    cfg.connection.tls = entry.value(QStringLiteral("tls"), true).toBool();
    cfg.connection.nick = entry.value(QStringLiteral("nick")).toString();
    cfg.connection.altNick = entry.value(QStringLiteral("altNick")).toString();
    if (cfg.connection.altNick.isEmpty() && !cfg.connection.nick.isEmpty())
        cfg.connection.altNick = cfg.connection.nick + QStringLiteral("_");
    cfg.connection.saslUser = entry.value(QStringLiteral("saslUser")).toString();
    cfg.connection.saslPassword = entry.value(QStringLiteral("saslPassword")).toString();
    cfg.connection.proxyHost = entry.value(QStringLiteral("proxyHost")).toString();
    cfg.connection.proxyPort = quint16(entry.value(QStringLiteral("proxyPort")).toUInt());
    cfg.autojoin = entry.value(QStringLiteral("autojoin")).toStringList();
    cfg.ignoreMasks = entry.value(QStringLiteral("ignore")).toStringList();
    cfg.notifyNicks = entry.value(QStringLiteral("notify")).toStringList();
    return cfg;
}

} // namespace ircade
