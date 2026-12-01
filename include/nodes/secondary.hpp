#ifndef GLOVER_NODES_SECONDARY_HPP
#define GLOVER_NODES_SECONDARY_HPP

#include "network.hpp"
#include "node.hpp"
#include <glove/glove.hpp>
#include <transport/tcp/client.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace nodes {

class Secondary : public Node {
    ::glove::Glove glove;
    std::optional<::transport::tcp::TcpClient> connection;
    bool udpMode = false;
    std::string udpPeer;
    std::uint16_t udpPort = 0;

    std::string httpPeer;
    std::uint16_t httpPort = 0;
    void runHttp();
    void runTcp();
    void runUdp();

public:
    Secondary();
    Secondary(::glove::Hand hand, const std::string& peer, std::uint16_t port,
              NodeTransport transport = NodeTransport::Tcp);
    void run() override;
};

} // namespace nodes

#endif // GLOVER_NODES_SECONDARY_HPP
