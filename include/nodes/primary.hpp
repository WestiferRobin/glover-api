#ifndef GLOVER_NODES_PRIMARY_HPP
#define GLOVER_NODES_PRIMARY_HPP

#include "network.hpp"
#include "node.hpp"
#include <glove/pair.hpp>
#include <transport/tcp/client.hpp>
#include <transport/tcp/server.hpp>
#include <transport/udp/receiver.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace nodes {

class Primary : public Node {
private:
    ::glove::GlovePair gloves;
    ::glove::Hand localHand;
    std::optional<::transport::tcp::TcpServer> upstream;
    std::optional<::transport::tcp::TcpClient> connection;
    std::optional<::transport::udp::UdpReceiver> udpUpstream;
    std::string udpPeer;
    std::uint16_t udpPort = 0;
    std::chrono::milliseconds udpTimeout = UDP_SESSION_TIMEOUT;
    std::string httpPeer;
    std::uint16_t httpPort = 0;
    HttpSubmissionMode httpSubmission = HttpSubmissionMode::Combined;
    void sendHttp(std::size_t index);
    void runHttp();
    void runLocal();
    void runTcp();
    void runUdp();

public:
    explicit Primary(::glove::Hand hand = ::glove::Hand::Right);
    Primary(::glove::Hand hand, const std::string& peer, std::uint16_t port,
            NodeTransport transport = NodeTransport::Tcp,
            HttpSubmissionMode submission = HttpSubmissionMode::Combined);
    Primary(::glove::Hand hand, const std::string& bindAddress, std::uint16_t listenPort,
            const std::string& peer, std::uint16_t port,
            NodeTransport transport = NodeTransport::Tcp,
            std::chrono::milliseconds timeout = UDP_SESSION_TIMEOUT,
            std::optional<NodeTransport> inbound = std::nullopt);
    void run() override;
};

} // namespace nodes

#endif // GLOVER_NODES_PRIMARY_HPP
