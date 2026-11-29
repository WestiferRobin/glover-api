#include <nodes/client.hpp>

#include <codec/glove_json.hpp>
#include <codec/glove_text.hpp>
#include <glove/glove.hpp>
#include <glove/pair.hpp>
#include <sessions/http.hpp>
#include <transport/http/server.hpp>
#include <transport/udp/envelope.hpp>

#include <array>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstddef>
#include <exception>
#include <iostream>
#include <mutex>
#include <optional>
#include <pthread.h>
#include <signal.h>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>

namespace nodes {

Client::Client(const std::string& bindAddress, std::uint16_t port, NodeTransport transport,
               std::chrono::milliseconds timeout)
    : udpTimeout(timeout) {
    if (transport == NodeTransport::Tcp) {
        server.emplace(bindAddress, port);
    } else if (transport == NodeTransport::Udp) {
        udpServer.emplace(bindAddress, port);
    } else {
        throw std::invalid_argument("Invalid node transport");
    }
}

void Client::runUdp() {
    std::array<bool, ::transport::udp::UDP_SAMPLE_COUNT> seen{};
    std::array<std::array<bool, ::glove::PAIR_FINGER_COUNT>, ::transport::udp::UDP_SAMPLE_COUNT>
        states{};
    try {
        udpServer->run(::transport::udp::UDP_SAMPLE_COUNT, udpTimeout,
                       [&](const std::string& datagram) {
                           const auto sample = ::transport::udp::parseUdpSample(datagram);
                           const auto state = ::codec::text::parseState(sample.payload);
                           if (seen[sample.index]) {
                               throw std::invalid_argument("Duplicate UDP sample index: " +
                                                           std::to_string(sample.index));
                           }
                           states[sample.index] = state;
                           seen[sample.index] = true;
                       });
    } catch (const std::exception& error) {
        throw std::runtime_error(std::string(error.what()) +
                                 ::transport::udp::missingUdpSamples(seen));
    }
    // Publish only a complete valid session, in fixture order regardless of arrival order.
    for (const auto& state : states) {
        std::cout << ::codec::text::serializeState(state) << '\n';
    }
}

void Client::run() {
    if (httpPort) {
        runHttp();
        return;
    }
    if (udpServer) {
        runUdp();
        return;
    }
    if (!server) {
        std::cout << "Client node started.\n";
        return;
    }
    server->run([](const std::string& payload) {
        const auto state = ::codec::text::parseState(payload);
        std::cout << ::codec::text::serializeState(state) << '\n';
    });
}

namespace {
::transport::http::HttpServerResponse getGloves(const ::transport::http::HttpRequest& request,
                                                ::sessions::HttpSession& session) {
    std::optional<::glove::GloveRole> role;
    try {
        role = sessions::detail::roleFilter(request.target);
    } catch (const std::invalid_argument& error) {
        return {400, error.what()};
    }
    const auto snapshot = session.snapshot(role);
    if (!snapshot) {
        return {204, ""};
    }
    if (role) {
        const auto& hand = *role == ::glove::GloveRole::Primary ? snapshot->slot.primary
                                                                : snapshot->slot.secondary;
        return {200, ::codec::json::individual(*role, hand->hand, snapshot->index, hand->state),
                "application/json"};
    }
    return {200, ::codec::json::combined(snapshot->index, *snapshot->slot.complete),
            "application/json"};
}

::transport::http::HttpServerResponse postGloves(const ::transport::http::HttpRequest& request,
                                                 ::sessions::HttpSession& session) {
    if (request.target.find('?') != std::string::npos) {
        return {400, "POST does not accept query parameters"};
    }
    if (!sessions::detail::isJsonContentType(request.contentType)) {
        return {415, "Expected application/json with optional UTF-8 charset"};
    }
    try {
        const auto input = ::codec::json::parse(request.body);
        if (const auto conflict = session.apply(input)) {
            return {409, conflict};
        }
        return {204, ""};
    } catch (const std::invalid_argument& error) {
        return {400, error.what()};
    } catch (...) {
        std::lock_guard lock(session.mutex);
        session.failed = true;
        session.changed.notify_one();
        throw;
    }
}

void registerRoutes(::transport::http::HttpServer& server, ::sessions::HttpSession& session) {
    server.get("/health", [](const ::transport::http::HttpRequest& request) {
        if (request.target.find('?') != std::string::npos) {
            return ::transport::http::HttpServerResponse{400,
                                                         "Health does not accept query parameters"};
        }
        return ::transport::http::HttpServerResponse{200, "{\"status\":\"ok\"}",
                                                     "application/json"};
    });
    server.get("/gloves", [&](const ::transport::http::HttpRequest& request) {
        return getGloves(request, session);
    });
    server.post("/gloves", [&](const ::transport::http::HttpRequest& request) {
        return postGloves(request, session);
    });
}

sigset_t blockStopSignals() {
    sigset_t signals;
    sigemptyset(&signals);
    sigaddset(&signals, SIGINT);
    sigaddset(&signals, SIGTERM);
    // This CLI execution ends the process; retain the mask through cleanup so
    // repeated stop signals cannot interrupt worker joins.
    const int error = pthread_sigmask(SIG_BLOCK, &signals, nullptr);
    if (error) {
        throw std::system_error(error, std::generic_category(), "HTTP signal mask");
    }
    return signals;
}

void supervise(::transport::http::HttpServer& server, ::sessions::HttpSession& session,
               const sigset_t& signals, const std::string& endpoint) {
    bool announced = false, printed = false;
    for (;;) {
        std::unique_lock lock(session.mutex);
        if (session.serverDone) {
            break;
        }
        if (!announced && server.isRunning()) {
            std::cerr << "HTTP Client listening on " << endpoint << '\n';
            announced = true;
        }
        sigset_t pending;
        if (sigpending(&pending)) {
            throw std::system_error(errno, std::generic_category(), "HTTP signals");
        }
        const bool stopping = sigismember(&pending, SIGINT) || sigismember(&pending, SIGTERM);
        if (stopping) {
            int received = 0;
            const int error = sigwait(&signals, &received);
            if (error) {
                throw std::system_error(error, std::generic_category(), "HTTP signal wait");
            }
        }
        if (!session.stream && !session.complete &&
            (stopping || std::chrono::steady_clock::now() >= session.deadline)) {
            session.failed = true;
        }
        if (!session.stream && session.complete && !session.failed && !printed) {
            const auto slots = session.slots;
            printed = true;
            lock.unlock();
            for (const auto& slot : slots) {
                std::cout << ::codec::text::serializeState(*slot.complete) << '\n';
            }
            std::cout.flush();
            lock.lock();
        }
        if (session.failed || stopping ||
            (!session.stream && session.complete && !session.stayOpen)) {
            session.stopped = true;
            lock.unlock();
            server.stop();
            break;
        }
        session.changed.wait_for(lock, std::chrono::milliseconds(50));
    }
}

// All callbacks have finished and the listener has joined before reading results.
void checkResult(const ::sessions::HttpSession& session) {
    if (session.serverError) {
        std::rethrow_exception(session.serverError);
    }
    if (session.stream) {
        if (session.failed || !session.stopped) {
            throw std::runtime_error("HTTP stream failed or listener stopped unexpectedly");
        }
        return;
    }
    if (session.failed || !session.complete) {
        std::string missing;
        for (std::size_t i = 0; i < session.slots.size(); ++i) {
            if (!session.slots[i].complete) {
                missing += (missing.empty() ? "" : ",") + std::to_string(i);
            }
        }
        throw std::runtime_error("HTTP session failed or incomplete; missing sample indices: " +
                                 (missing.empty() ? "none" : missing));
    }
}
} // namespace

Client::Client(const std::string& address, std::uint16_t port, HttpSubmissionMode submission,
               std::chrono::milliseconds timeout, bool stayOpen, bool stream)
    : httpAddress(address), httpPort(port), httpSubmission(submission), httpStayOpen(stayOpen),
      httpStream(stream), httpTimeout(timeout) {
    if (!port || timeout.count() <= 0 || timeout.count() > INT_MAX ||
        (submission != HttpSubmissionMode::Combined &&
         submission != HttpSubmissionMode::Individual) ||
        (stream && submission != HttpSubmissionMode::Combined)) {
        throw std::invalid_argument("Invalid HTTP Client configuration");
    }
}

void Client::runHttp() {
    ::transport::http::HttpServer server(httpAddress, httpPort);
    ::sessions::HttpSession session(httpSubmission, httpTimeout, httpStayOpen, httpStream);
    registerRoutes(server, session);
    const auto signals = blockStopSignals();
    // Captures remain alive until run() and all its callbacks have finished.
    std::thread runner([&] {
        std::exception_ptr error;
        try {
            server.run();
        } catch (...) {
            error = std::current_exception();
        }
        std::lock_guard lock(session.mutex);
        session.serverError = error;
        session.serverDone = true;
        session.changed.notify_one();
    });
    try {
        supervise(server, session, signals, httpAddress + ':' + std::to_string(httpPort));
        runner.join();
    } catch (...) {
        server.stop();
        runner.join();
        throw;
    }
    checkResult(session);
}
} // namespace nodes
