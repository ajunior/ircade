#pragma once

#include "network.h"

#include <QObject>

namespace ircade {

// Root object: the set of configured networks.
class Client : public QObject
{
    Q_OBJECT

public:
    explicit Client(QObject *parent = nullptr);

    Network *addNetwork(const Network::Config &config);
    void removeNetwork(Network *network);
    QList<Network *> networks() const { return m_networks; }

signals:
    void networkAdded(ircade::Network *network);
    void networkAboutToBeRemoved(ircade::Network *network);

private:
    QList<Network *> m_networks;
};

} // namespace ircade
