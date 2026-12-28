#include "client.h"

namespace ircade {

Client::Client(QObject *parent) : QObject(parent) {}

Network *Client::addNetwork(const Network::Config &config)
{
    auto *network = new Network(config, this);
    m_networks.append(network);
    emit networkAdded(network);
    return network;
}

void Client::removeNetwork(Network *network)
{
    if (!m_networks.removeOne(network))
        return;
    emit networkAboutToBeRemoved(network);
    network->disconnectFromServer();
    network->deleteLater();
}

} // namespace ircade
