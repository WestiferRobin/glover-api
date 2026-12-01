#ifndef GLOVER_CLI_CONFIGURATION_HPP
#define GLOVER_CLI_CONFIGURATION_HPP

#include <glove/glove.hpp>
#include <nodes/network.hpp>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace cli {
struct NodeConfiguration {
    ::nodes::NodeTransport transport = ::nodes::NodeTransport::Tcp;
    std::chrono::milliseconds timeout = ::nodes::UDP_SESSION_TIMEOUT;
    ::nodes::HttpSubmissionMode submission = ::nodes::HttpSubmissionMode::Combined;
    bool stayOpen = true;
    bool stream = false;
    std::optional<::nodes::NodeTransport> inbound;
    ::glove::Hand hand = ::glove::Hand::Right;
    std::string bindAddress;
    std::uint16_t listenPort = 0;
    std::string address;
    std::uint16_t port = 0;
};

struct HttpOptions {
    std::string address;
    std::uint16_t port = 0;
    std::string path;
    std::string body;
    std::string contentType = "text/plain";
};

} // namespace cli

#endif // GLOVER_CLI_CONFIGURATION_HPP
