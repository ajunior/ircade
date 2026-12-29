#pragma once

#include "bufferlistmodel.h"
#include "configstore.h"
#include "credentialstore.h"
#include "dccmanager.h"
#include "logger.h"
#include "notifier.h"
#include "scriptengine.h"

#include <QObject>

namespace ircade {

// The QML-facing application object: owns the Client, the sidebar model and
// the saved-network store; routes user input through the command dispatcher.
// Registered in main.cpp (qmlRegisterType) so it stays testable without QML.
class AppController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *buffers READ buffersObject CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(QObject *currentBuffer READ currentBufferObject NOTIFY currentChanged)
    Q_PROPERTY(QObject *currentNetwork READ currentNetworkObject NOTIFY currentChanged)
    Q_PROPERTY(QVariantList savedNetworks READ savedNetworks NOTIFY savedNetworksChanged)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList urls READ urls NOTIFY urlsChanged)
    Q_PROPERTY(QObject *dcc READ dccObject CONSTANT)

public:
    explicit AppController(QObject *parent = nullptr);
    // Test constructor: custom config path, no auto-connect.
    AppController(const QString &configPath, QObject *parent);

    // Connect every saved network flagged autoConnect. Called once at startup.
    Q_INVOKABLE void connectStartupNetworks();

    Client *client() const { return m_client; }
    BufferListModel *buffers() const { return m_buffers; }
    QObject *buffersObject() const { return m_buffers; }

    int currentIndex() const { return m_currentIndex; }
    void setCurrentIndex(int index);
    Buffer *currentBuffer() const { return m_buffers->bufferAt(m_currentIndex); }
    Network *currentNetwork() const { return m_buffers->networkAt(m_currentIndex); }
    QObject *currentBufferObject() const { return currentBuffer(); }
    QObject *currentNetworkObject() const { return currentNetwork(); }

    QVariantList savedNetworks() const { return m_store.savedNetworks(); }

    // Input line: either a /command or a message to the current buffer.
    Q_INVOKABLE void submitInput(const QString &text);

    // Candidates for the word being completed: /commands, channel nicks,
    // buffer names. Sorted, case-insensitively prefix-matched.
    Q_INVOKABLE QStringList completionsFor(const QString &prefix) const;

    Q_INVOKABLE void selectBuffer(int index) { setCurrentIndex(index); }
    Q_INVOKABLE void closeBuffer(int index);

    // [{label, idx}] for the buffer-switcher command palette.
    Q_INVOKABLE QVariantList paletteItems() const;

    QVariantMap settings() const { return m_store.settings(); }
    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);

    // "keychain" if the OS secret service will hold new passwords, else "file".
    Q_INVOKABLE QString credentialStorage() const
    {
        return m_creds.available() ? QStringLiteral("keychain") : QStringLiteral("file");
    }

    DccManager *dcc() const { return m_dcc; }
    QObject *dccObject() const { return m_dcc; }

    // Scripting: view/reload the combined script source shown in the editor.
    Q_INVOKABLE QString scriptSource() const;
    Q_INVOKABLE QStringList reloadScripts(const QString &source); // save + reload; returns notes

    // Script-defined popup items for a context menu; [{label, command, separator}].
    Q_INVOKABLE QVariantList scriptMenu(const QString &context, const QString &selection);
    // Run a popup item's command with the given selection as $1.
    Q_INVOKABLE void runScriptMenuCommand(const QString &command, const QString &selection);
    // Called from the offer-confirmation UI.
    Q_INVOKABLE void acceptDccSend(quint64 offerId, bool resume);
    Q_INVOKABLE void acceptDccChat(quint64 offerId);
    Q_INVOKABLE void declineDcc(quint64 offerId) { m_dcc->declineOffer(offerId); }

    // URL grabber: [{url, buffer, nick}] most-recent-last, bounded.
    QVariantList urls() const { return m_urls; }
    Q_INVOKABLE void copyToClipboard(const QString &text) const;
    Q_INVOKABLE void openUrl(const QString &url) const; // http/https only
    Q_INVOKABLE void openHelp(); // F1: launches freesbee-help ircade, else /help

    Q_INVOKABLE void saveNetwork(const QVariantMap &entry);
    Q_INVOKABLE void removeSavedNetwork(const QString &name);
    Q_INVOKABLE void connectToSaved(const QString &name);
    Q_INVOKABLE void connectAdHoc(const QString &host, quint16 port, bool tls,
                                  const QString &nick);

signals:
    void currentChanged();
    void savedNetworksChanged();
    void settingsChanged();
    void urlsChanged();
    void channelListRequested(); // tells the UI to open the /list dialog
    // Peer offered a DCC transfer/chat; the UI must confirm before anything runs.
    void dccOfferReceived(quint64 id, const QString &peerNick, int type,
                          const QString &fileName, quint64 fileSize, const QString &proposedPath);
    void dccChatOpened(ircade::DccChat *chat);

private:
    void init();
    Network *ensureNetwork(const Network::Config &config); // reuse by name, else create
    void watchNetwork(Network *network);
    void runCommand(const QString &name, const QString &args);
    void feedback(const QString &text); // error/info line into the current buffer
    bool requireNetwork(Network *&network);
    void applySettings();
    void persistNetworkLists(Network *network); // sync ignore/notify into the store
    void grabUrls(Buffer *buffer, const Buffer::Line &line);
    void offerFileToPeer(Network *network, const QString &nick, const QString &filePath);
    void offerChatToPeer(Network *network, const QString &nick);

    Client *m_client = nullptr;
    BufferListModel *m_buffers = nullptr;
    CredentialStore m_creds; // declared before m_store: it may reference this
    ConfigStore m_store;
    Logger *m_logger = nullptr;
    Notifier *m_notifier = nullptr;
    DccManager *m_dcc = nullptr;
    ScriptEngine *m_scripts = nullptr;
    QString m_scriptPath;
    QVariantList m_urls;
    int m_currentIndex = -1;
};

} // namespace ircade
