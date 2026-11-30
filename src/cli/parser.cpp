#include <cli/parser.hpp>

#include <nodes/client.hpp>
#include <nodes/network.hpp>
#include <nodes/primary.hpp>
#include <nodes/secondary.hpp>

#include <arpa/inet.h>
#include <charconv>
#include <chrono>
#include <climits>
#include <map>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <utility>

namespace cli {
namespace {
using Options = std::map<std::string, std::string>;

bool allowsOption(const std::string& command, const std::string& key, bool post) {
    if (command == "http") {
        return key == "--port" || key == "--host" || key == "--path" ||
               (post && (key == "--body" || key == "--content-type"));
    }
    return key == "--transport" || key == "--port" ||
           ((command == "primary" || command == "client") && key == "--timeout-ms") ||
           (command == "client" &&
            (key == "--bind" || key == "--stay-open" || key == "--stream")) ||
           ((command == "client" || command == "primary") && key == "--submission") ||
           ((command == "primary" || command == "secondary") &&
            (key == "--peer" || key == "--hand")) ||
           (command == "primary" &&
            (key == "--bind" || key == "--listen-port" || key == "--upstream-transport"));
}

Options collectOptions(const std::string& command, int argc, char* argv[], int firstOption,
                       bool post = false) {
    Options options;
    for (int i = firstOption; i < argc; i += 2) {
        const std::string key = argv[i];
        if (!allowsOption(command, key, post)) {
            const std::string prefix =
                command == "http" ? "Unsupported HTTP option: " : "Unsupported option: ";
            throw std::invalid_argument(prefix + key);
        }
        // An HTTP body is opaque: empty and option-like values are intentional.
        const bool body = command == "http" && key == "--body";
        if (i + 1 >= argc || (!body && std::string(argv[i + 1]).starts_with("--"))) {
            throw std::invalid_argument("Missing value for " + key);
        }
        if (!options.emplace(key, argv[i + 1]).second) {
            throw std::invalid_argument("Duplicate option: " + key);
        }
    }
    return options;
}

std::uint16_t parsePort(const std::string& text) {
    unsigned int number = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || number == 0 ||
        number > 65535) {
        throw std::invalid_argument("Port must be an integer from 1 to 65535");
    }
    return static_cast<std::uint16_t>(number);
}

bool parseBoolean(const std::string& text, const char* diagnostic) {
    if (text != "true" && text != "false") {
        throw std::invalid_argument(diagnostic);
    }
    return text == "true";
}

void validateAddress(const std::string& address) {
    in_addr parsed{};
    if (inet_pton(AF_INET, address.c_str(), &parsed) != 1) {
        throw std::invalid_argument("Expected a numeric IPv4 address");
    }
}

const std::string& requiredHttpValue(const Options& options, const std::string& key) {
    const auto found = options.find(key);
    if (found == options.end()) {
        throw std::invalid_argument("Missing required HTTP option: " + key);
    }
    if (key != "--body" && found->second.empty()) {
        throw std::invalid_argument("Empty value for " + key);
    }
    return found->second;
}

ParsedCommand parseHttp(int argc, char* argv[]) {
    if (argc < 3) {
        throw std::invalid_argument("HTTP requires get or post");
    }
    const std::string subcommand = argv[2];
    const bool post = subcommand == "post";
    if (!post && subcommand != "get") {
        throw std::invalid_argument("Unknown HTTP action: " + subcommand);
    }
    const auto options = collectOptions("http", argc, argv, 3, post);
    HttpOptions config;
    config.address = requiredHttpValue(options, "--host");
    config.port = parsePort(requiredHttpValue(options, "--port"));
    config.path = requiredHttpValue(options, "--path");
    if (post) {
        config.body = requiredHttpValue(options, "--body");
        if (options.contains("--content-type")) {
            config.contentType = requiredHttpValue(options, "--content-type");
        }
    }
    return {post ? Action::HttpPost : Action::HttpGet, {}, {}, std::move(config)};
}

void configureTransport(const std::string& command, const Options& options,
                        NodeConfiguration& config) {
    const std::string addressKey = command == "client" ? "--bind" : "--peer";
    if (!options.contains("--transport") || !options.contains("--port") ||
        !options.contains(addressKey)) {
        throw std::invalid_argument("Network mode requires --transport, " + addressKey +
                                    " and --port");
    }
    const auto& transport = options.at("--transport");
    if (transport != "tcp" && transport != "udp" && transport != "http") {
        throw std::invalid_argument("Transport must be tcp, udp or http");
    }
    config.transport = transport == "http"  ? ::nodes::NodeTransport::Http
                       : transport == "udp" ? ::nodes::NodeTransport::Udp
                                            : ::nodes::NodeTransport::Tcp;
    if (config.transport == ::nodes::NodeTransport::Http) {
        config.timeout = ::nodes::HTTP_SESSION_TIMEOUT;
    }
    if (options.contains("--upstream-transport")) {
        if (config.transport != ::nodes::NodeTransport::Http || !options.contains("--bind") ||
            !options.contains("--listen-port")) {
            throw std::invalid_argument(
                "--upstream-transport requires HTTP Primary relay endpoints");
        }
        const auto& value = options.at("--upstream-transport");
        if (value != "tcp" && value != "udp") {
            throw std::invalid_argument("Upstream transport must be tcp or udp");
        }
        config.inbound = value == "tcp" ? ::nodes::NodeTransport::Tcp : ::nodes::NodeTransport::Udp;
    }
    if (command == "primary" && config.transport == ::nodes::NodeTransport::Http &&
        (options.contains("--bind") || options.contains("--listen-port")) && !config.inbound) {
        throw std::invalid_argument("HTTP relay requires explicit --upstream-transport");
    }
}

void configureHttp(const std::string& command, const Options& options, NodeConfiguration& config) {
    if ((options.contains("--submission") || options.contains("--stay-open")) &&
        config.transport != ::nodes::NodeTransport::Http) {
        throw std::invalid_argument("--submission and --stay-open require HTTP");
    }
    if (options.contains("--submission")) {
        const auto& value = options.at("--submission");
        if (value != "combined" && value != "individual") {
            throw std::invalid_argument("Submission must be combined or individual");
        }
        config.submission = value == "combined" ? ::nodes::HttpSubmissionMode::Combined
                                                : ::nodes::HttpSubmissionMode::Individual;
    }
    if (command == "primary" && config.inbound &&
        config.submission != ::nodes::HttpSubmissionMode::Combined) {
        throw std::invalid_argument("HTTP relay requires combined submission");
    }
    if (options.contains("--stream")) {
        if (config.transport != ::nodes::NodeTransport::Http) {
            throw std::invalid_argument("--stream requires HTTP Client");
        }
        config.stream = parseBoolean(options.at("--stream"), "Stream must be true or false");
        if (config.stream &&
            (config.submission != ::nodes::HttpSubmissionMode::Combined ||
             options.contains("--timeout-ms") || options.contains("--stay-open"))) {
            throw std::invalid_argument(
                "Streaming requires combined submission without --timeout-ms or --stay-open");
        }
    }
    if (options.contains("--stay-open")) {
        config.stayOpen =
            parseBoolean(options.at("--stay-open"), "Stay-open must be true or false");
    }
}

void configureTimeout(const std::string& command, const Options& options,
                      NodeConfiguration& config) {
    if (!options.contains("--timeout-ms")) {
        return;
    }
    if (config.transport != ::nodes::NodeTransport::Udp &&
        config.inbound != ::nodes::NodeTransport::Udp &&
        !(config.transport == ::nodes::NodeTransport::Http && command == "client")) {
        throw std::invalid_argument(
            "--timeout-ms is only supported by UDP receivers or HTTP Client");
    }
    const auto& text = options.at("--timeout-ms");
    int number = 0;
    const auto result = std::from_chars(text.data(), text.data() + text.size(), number);
    if (result.ec != std::errc{} || result.ptr != text.data() + text.size() || number <= 0) {
        throw std::invalid_argument("Timeout must be an integer from 1 to " +
                                    std::to_string(INT_MAX));
    }
    config.timeout = std::chrono::milliseconds(number);
}

void configureEndpoints(const std::string& command, const Options& options,
                        NodeConfiguration& config) {
    config.address = options.at(command == "client" ? "--bind" : "--peer");
    validateAddress(config.address);
    config.port = parsePort(options.at("--port"));
    if (command == "secondary" && !options.contains("--hand")) {
        throw std::invalid_argument("Secondary network mode requires --hand");
    }
    if (options.contains("--hand")) {
        const auto& value = options.at("--hand");
        if (value != "left" && value != "right") {
            throw std::invalid_argument("Hand must be left or right");
        }
        config.hand = value == "left" ? ::glove::Hand::Left : ::glove::Hand::Right;
    }
    if (command == "primary") {
        if (options.contains("--bind") != options.contains("--listen-port")) {
            throw std::invalid_argument(
                "Primary inbound mode requires both --bind and --listen-port");
        }
        if (config.transport == ::nodes::NodeTransport::Udp && !options.contains("--bind")) {
            throw std::invalid_argument("UDP primary requires --bind and --listen-port");
        }
        if (options.contains("--bind")) {
            config.bindAddress = options.at("--bind");
            validateAddress(config.bindAddress);
            config.listenPort = parsePort(options.at("--listen-port"));
        }
    }
}

NodeConfiguration parseNodeConfiguration(const std::string& command, const Options& options) {
    NodeConfiguration config;
    if (!options.empty()) {
        // Preserve rejection precedence when several supplied values are invalid.
        configureTransport(command, options, config);
        configureHttp(command, options, config);
        configureTimeout(command, options, config);
        configureEndpoints(command, options, config);
    }
    return config;
}

std::unique_ptr<::nodes::Node> constructNode(const std::string& command,
                                             const NodeConfiguration& config, bool local) {
    if (command == "primary") {
        if (local) {
            return std::make_unique<::nodes::Primary>();
        }
        if (config.listenPort != 0) {
            return std::make_unique<::nodes::Primary>(
                config.hand, config.bindAddress, config.listenPort, config.address, config.port,
                config.transport, config.timeout, config.inbound);
        }
        return std::make_unique<::nodes::Primary>(config.hand, config.address, config.port,
                                                  config.transport, config.submission);
    }
    if (command == "secondary") {
        if (local) {
            return std::make_unique<::nodes::Secondary>();
        }
        return std::make_unique<::nodes::Secondary>(config.hand, config.address, config.port,
                                                    config.transport);
    }
    if (local) {
        return std::make_unique<::nodes::Client>();
    }
    if (config.transport == ::nodes::NodeTransport::Http) {
        return std::make_unique<::nodes::Client>(config.address, config.port, config.submission,
                                                 config.timeout, config.stayOpen, config.stream);
    }
    return std::make_unique<::nodes::Client>(config.address, config.port, config.transport,
                                             config.timeout);
}
} // namespace

void printHelp(std::ostream& output) {
    output
        << "Usage: glove [command] [network options]\n\n"
        << "Commands:\n"
        << "  mock        Run the five-state glove simulation (default)\n"
        << "  primary     Run the primary glove node\n"
        << "  secondary   Run the secondary glove node\n"
        << "  client      Run the laptop client node\n\n"
        << "  http        Run generic HTTP get or post\n\n"
        << "Options:\n"
        << "  -h, --help  Show this help message\n\n"
        << "TCP modes (numeric IPv4, port 1-65535):\n"
        << "  primary --transport tcp --peer ADDRESS --port PORT [--hand left|right]\n"
        << "    Add --bind ADDRESS --listen-port PORT for three-node mode.\n"
        << "  secondary --transport tcp --hand left|right --peer ADDRESS --port PORT\n"
        << "  client  --transport tcp --bind ADDRESS --port PORT\n"
        << "UDP three-node mode: use --transport udp with the same endpoints and hands.\n"
        << "  UDP primary requires --bind and --listen-port in addition to --peer and --port.\n"
        << "  UDP primary/client accept --timeout-ms N (1..2147483647; default 5000).\n"
        << "  Start Client, then Primary, then Secondary; wait for each receiver to bind.\n"
        << "Primary defaults to right; Secondary requires a hand in network mode.\n"
        << "Bare primary stays local; bare secondary/client remain startup smoke tests.\n\n"
        << "HTTP API (Client server, combined/relay Primary, and direct glove senders):\n"
        << "  client --transport http --bind ADDRESS --port PORT\n"
        << "    [--submission combined|individual] [--timeout-ms N] [--stay-open true|false]\n"
        << "    Defaults: combined, 30000 ms, true. Routes: GET /health, GET/POST /gloves.\n"
        << "    [--stream true|false] (default false): continuous combined HTTP Client.\n"
        << "    Stream true forbids --timeout-ms and --stay-open; stops on Ctrl-C/SIGTERM.\n"
        << "  primary --transport http --peer ADDRESS --port PORT [--hand left|right] "
           "[--submission combined|individual]\n"
        << "    Relay: add --upstream-transport tcp|udp --bind ADDRESS --listen-port PORT.\n"
        << "    UDP upstream accepts --timeout-ms N; TCP upstream remains blocking.\n"
        << "  secondary --transport http --hand left|right --peer ADDRESS --port PORT\n"
        << "    Direct senders require Client --submission individual; relays require combined.\n"
        << "  http get --host HOST --port PORT --path PATH\n"
        << "  http post --host HOST --port PORT --path PATH --body BODY [--content-type TYPE]\n"
        << "  POST defaults to text/plain; --body accepts an empty string or option-like text.\n"
        << "  Response body goes unchanged to stdout; HTTP status goes to stderr.\n"
        << "  Complete HTTP responses exit 0, including 4xx/5xx; argument/transport errors exit "
           "1.\n"
        << "  Stop the Client server with Ctrl-C or SIGTERM.\n";
}

ParsedCommand parse(int argc, char* argv[]) {
    const std::string command = argc == 1 ? "mock" : argv[1];
    if (command == "http") {
        return parseHttp(argc, argv);
    }
    if (argc > 2 && command != "primary" && command != "client" && command != "secondary") {
        throw std::invalid_argument("This command does not accept options");
    }
    if (command == "--help" || command == "-h") {
        return {Action::Help, {}, {}};
    }
    if (command == "mock") {
        return {Action::Mock, {}, {}};
    }
    if (command != "primary" && command != "secondary" && command != "client") {
        return {Action::UnknownCommand, {}, command};
    }
    const auto options = collectOptions(command, argc, argv, 2);
    const auto config = parseNodeConfiguration(command, options);
    return {Action::Node, constructNode(command, config, options.empty()), {}};
}

} // namespace cli
