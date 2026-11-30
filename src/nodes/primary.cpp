#include <nodes/primary.hpp>

#include <codec/glove_json.hpp>
#include <codec/glove_text.hpp>
#include <mock.hpp>
#include <transport/http/client.hpp>
#include <transport/udp/envelope.hpp>
#include <transport/udp/sender.hpp>

#include <iostream>
#include <stdexcept>

namespace nodes {

namespace {
::glove::GlovePair makePair(::glove::Hand hand) {
    // Glove validates the configured hand before selecting its opposite.
    ::glove::Glove local(hand, ::glove::GloveRole::Primary);
    ::glove::Glove remote(hand == ::glove::Hand::Left ? ::glove::Hand::Right : ::glove::Hand::Left,
                          ::glove::GloveRole::Secondary);
    return hand == ::glove::Hand::Left ? ::glove::GlovePair(local, remote)
                                       : ::glove::GlovePair(remote, local);
}

void combineStates(::glove::GlovePair& gloves, ::glove::Hand localHand,
                   const ::mock::MockSample& local, const ::glove::HandState& remote) {
    if (localHand == ::glove::Hand::Left) {
        gloves.setLeftState(local.left);
        gloves.setRightState(remote.state);
    } else {
        gloves.setLeftState(remote.state);
        gloves.setRightState(local.right);
    }
}
} // namespace

Primary::Primary(::glove::Hand hand) : gloves(makePair(hand)), localHand(hand) {}

Primary::Primary(::glove::Hand hand, const std::string& peer, std::uint16_t port,
                 NodeTransport transport, HttpSubmissionMode submission)
    : gloves(makePair(hand)), localHand(hand), httpSubmission(submission) {
    if ((submission != HttpSubmissionMode::Combined &&
         submission != HttpSubmissionMode::Individual) ||
        (submission == HttpSubmissionMode::Individual && transport != NodeTransport::Http)) {
        throw std::invalid_argument("Individual submission requires HTTP");
    }
    if (transport == NodeTransport::Tcp) {
        connection.emplace(peer, port);
    } else if (transport == NodeTransport::Http) {
        if (!port) {
            throw std::invalid_argument("HTTP port must be nonzero");
        }
        httpPeer = peer;
        httpPort = port;
    } else {
        throw std::invalid_argument("Two-node Primary requires TCP or HTTP");
    }
}

Primary::Primary(::glove::Hand hand, const std::string& bindAddress, std::uint16_t listenPort,
                 const std::string& peer, std::uint16_t port, NodeTransport transport,
                 std::chrono::milliseconds timeout, std::optional<NodeTransport> inbound)
    : gloves(makePair(hand)), localHand(hand), udpTimeout(timeout) {
    if (inbound && transport != NodeTransport::Http) {
        throw std::invalid_argument("Explicit upstream transport requires HTTP outbound");
    }
    if (transport == NodeTransport::Http) {
        if (!inbound || (*inbound != NodeTransport::Tcp && *inbound != NodeTransport::Udp) ||
            !port) {
            throw std::invalid_argument("HTTP relay requires TCP or UDP upstream and a valid port");
        }
        httpPeer = peer;
        httpPort = port;
        if (*inbound == NodeTransport::Tcp) {
            upstream.emplace(bindAddress, listenPort);
        } else {
            udpUpstream.emplace(bindAddress, listenPort);
        }
    } else if (transport == NodeTransport::Tcp) {
        upstream.emplace(bindAddress, listenPort);
        connection.emplace(peer, port);
    } else if (transport == NodeTransport::Udp) {
        udpUpstream.emplace(bindAddress, listenPort);
        udpPeer = peer;
        udpPort = port;
    } else {
        throw std::invalid_argument("Invalid node transport");
    }
}

void Primary::runUdp() {
    std::array<bool, ::transport::udp::UDP_SAMPLE_COUNT> seen{};
    std::optional<std::size_t> receivingIndex;
    try {
        std::optional<::transport::udp::UdpSender> sender;
        if (!httpPort) {
            sender.emplace(udpPeer, udpPort);
        }
        udpUpstream->run(
            ::transport::udp::UDP_SAMPLE_COUNT, udpTimeout, [&](const std::string& datagram) {
                receivingIndex.reset();
                const auto sample = ::transport::udp::parseUdpSample(datagram);
                receivingIndex = sample.index;
                const auto remote = ::codec::text::parseHandState(sample.payload);
                if (remote.hand == localHand) {
                    throw std::invalid_argument(
                        "Secondary must represent the opposite physical hand");
                }
                if (seen[sample.index]) {
                    throw std::invalid_argument("Duplicate UDP sample index: " +
                                                std::to_string(sample.index));
                }
                const auto& local = ::mock::mockSamples().at(sample.index);
                combineStates(gloves, localHand, local, remote);
                if (httpPort) {
                    sendHttp(sample.index);
                } else {
                    sender->send(::transport::udp::serializeUdpSample(
                        sample.index, ::codec::text::serializeState(gloves.getState())));
                }
                seen[sample.index] = true;
                receivingIndex.reset();
            });
    } catch (const std::exception& error) {
        std::string context;
        if (httpPort) {
            const auto sample = receivingIndex ? std::to_string(*receivingIndex) : "unknown";
            context = "UDP reception/relay sample " + sample + ": ";
        }
        throw std::runtime_error(context + error.what() +
                                 ::transport::udp::missingUdpSamples(seen));
    }
}

void Primary::runLocal() {
    for (const auto& sample : ::mock::mockSamples()) {
        gloves.setLeftState(sample.left);
        gloves.setRightState(sample.right);
        ::mock::printMockState(std::cout, gloves.getState());
    }
}

void Primary::runTcp() {
    std::size_t accepted = 0;
    try {
        if (connection) {
            connection->connect();
        }
        if (upstream) {
            upstream->run([&](const std::string& payload) {
                const auto remote = ::codec::text::parseHandState(payload);
                if (remote.hand == localHand) {
                    throw std::invalid_argument(
                        "Secondary must represent the opposite physical hand");
                }
                if (accepted == ::mock::mockSamples().size()) {
                    throw std::runtime_error("Unexpected Secondary sample after five samples");
                }
                // Deterministic fixture pairing, not synchronized sensor sampling.
                const auto& local = ::mock::mockSamples()[accepted];
                combineStates(gloves, localHand, local, remote);
                if (httpPort) {
                    sendHttp(accepted);
                } else {
                    connection->send(::codec::text::serializeState(gloves.getState()) + '\n');
                }
                ++accepted;
            });
            if (accepted != ::mock::mockSamples().size()) {
                throw std::runtime_error("Secondary disconnected before five samples");
            }
        } else {
            for (const auto& sample : ::mock::mockSamples()) {
                gloves.setLeftState(sample.left);
                gloves.setRightState(sample.right);
                connection->send(::codec::text::serializeState(gloves.getState()) + '\n');
            }
        }
        if (connection) {
            connection->disconnect();
        }
    } catch (const std::exception& error) {
        if (connection) {
            connection->disconnect();
        }
        if (httpPort) {
            const auto context = "TCP reception/relay sample " + std::to_string(accepted) + ": ";
            throw std::runtime_error(context + error.what());
        }
        throw;
    }
}

void Primary::sendHttp(std::size_t index) {
    try {
        ::transport::http::HttpClient client(httpPeer, httpPort);
        const auto body =
            httpSubmission == HttpSubmissionMode::Combined
                ? ::codec::json::combinedSubmission(localHand, index, gloves.getState())
                : ::codec::json::individual(::glove::GloveRole::Primary, localHand, index,
                                            localHand == ::glove::Hand::Left
                                                ? gloves.getLeftState()
                                                : gloves.getRightState());
        const auto response = client.post("/gloves", body, "application/json");
        if (response.status != 204) {
            throw std::runtime_error("expected HTTP 204, received HTTP " +
                                     std::to_string(response.status));
        }
    } catch (const std::exception& error) {
        throw std::runtime_error("HTTP forwarding sample " + std::to_string(index) + " to " +
                                 httpPeer + ':' + std::to_string(httpPort) + ": " + error.what());
    }
}

void Primary::runHttp() {
    const auto& samples = ::mock::mockSamples();
    for (std::size_t index = 0; index < samples.size(); ++index) {
        if (httpSubmission == HttpSubmissionMode::Combined || localHand == ::glove::Hand::Left) {
            gloves.setLeftState(samples[index].left);
        }
        if (httpSubmission == HttpSubmissionMode::Combined || localHand == ::glove::Hand::Right) {
            gloves.setRightState(samples[index].right);
        }
        sendHttp(index);
    }
}

void Primary::run() {
    if (udpUpstream) {
        runUdp();
    } else if (upstream || connection) {
        runTcp();
    } else if (httpPort) {
        runHttp();
    } else {
        runLocal();
    }
}
} // namespace nodes
