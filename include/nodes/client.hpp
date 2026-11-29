#ifndef GLOVER_NODES_CLIENT_HPP
#define GLOVER_NODES_CLIENT_HPP

#include "network.hpp"
#include "node.hpp"
#include <transport/tcp/server.hpp>
#include <transport/udp/receiver.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace nodes {

class Client : public Node {
private:
    std::optional<::transport::tcp::TcpServer> server;
    std::optional<::transport::udp::UdpReceiver> udpServer;
    std::chrono::milliseconds udpTimeout = UDP_SESSION_TIMEOUT;
    void runUdp();
    void runHttp();
    std::string httpAddress;
    std::uint16_t httpPort = 0;
    HttpSubmissionMode httpSubmission = HttpSubmissionMode::Combined;
    bool httpStayOpen = true;
    bool httpStream = false;
    std::chrono::milliseconds httpTimeout = HTTP_SESSION_TIMEOUT;

public:
    Client() = default;
    Client(const std::string& bindAddress, std::uint16_t port,
           NodeTransport transport = NodeTransport::Tcp,
           std::chrono::milliseconds timeout = UDP_SESSION_TIMEOUT);
    Client(const std::string& bindAddress, std::uint16_t port, HttpSubmissionMode submission,
           std::chrono::milliseconds timeout = HTTP_SESSION_TIMEOUT, bool stayOpen = true,
           bool stream = false);
    void run() override;
};

} // namespace nodes

#endif // GLOVER_NODES_CLIENT_HPP
