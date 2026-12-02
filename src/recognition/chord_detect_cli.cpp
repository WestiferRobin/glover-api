#include <recognition/chord_detector.hpp>
#include <transport/http/client.hpp>
#include <glove/pair.hpp>
#include <nlohmann/json.hpp>

#include <iostream>
#include <string>
#include <array>
#include <stdexcept>
#include <cstdint>

using json = nlohmann::json;

// Store the API connection settings.
struct ApiAddress {
    std::string host;
    std::uint16_t port;
};

// Convert the HTTP address into a host and port.
ApiAddress parseAddress(const std::string& address) {
    const std::string prefix = "http://";

    if (address.rfind(prefix, 0) != 0) {
        throw std::invalid_argument(
            "API address must start with http://");
    }

    std::string hostPort = address.substr(prefix.size());

    if (!hostPort.empty() && hostPort.back() == '/') {
        hostPort.pop_back();
    }

    const auto colon = hostPort.find(':');

    std::string host = hostPort.substr(0, colon);
    int port = 80;

    if (colon != std::string::npos) {
        const auto portText = hostPort.substr(colon + 1);

        if (portText.empty() ||
            portText.find_first_not_of("0123456789")
                != std::string::npos) {
            throw std::invalid_argument("Invalid API port");
        }

        port = std::stoi(portText);
    }

    if (host.empty() ||
        host.find_first_of("/?#: \t\r\n") != std::string::npos ||
        port < 1 || port > 65535) {
        throw std::invalid_argument("Invalid API address");
    }

    return {host, static_cast<std::uint16_t>(port)};
}

// Convert both JSON hand arrays into one finger state.
std::array<bool, glove::PAIR_FINGER_COUNT>
parseFingerState(const json& data) {

    std::array<bool, glove::PAIR_FINGER_COUNT> state{};

    const auto& left = data.at("left");
    const auto& right = data.at("right");

    if (!left.is_array() || !right.is_array() ||
        left.size() != glove::FINGER_COUNT ||
        right.size() != glove::FINGER_COUNT) {
        throw std::runtime_error("Invalid finger arrays");
    }

    for (std::size_t i = 0; i < glove::FINGER_COUNT; ++i) {

        if (!left[i].is_number_integer() ||
            !right[i].is_number_integer() ||
            (left[i] != 0 && left[i] != 1) ||
            (right[i] != 0 && right[i] != 1)) {
            throw std::runtime_error("Invalid finger value");
        }

        state[i] = (left[i] == 1);
        state[i + glove::FINGER_COUNT] = (right[i] == 1);
    }

    return state;
}

int main(int argc, char* argv[]) {
    try {
        std::string api;
        int latestIndex = 5;

        // Read Eduardo's command-line arguments.
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];

            if (argument == "--IP" && i + 1 < argc) {
                api = argv[++i];
            }
            else if (argument == "--Latest-Index" &&
                     i + 1 < argc) {

                const std::string value = argv[++i];

                if (value.size() != 1 ||
                    value[0] < '0' || value[0] > '5') {
                    throw std::invalid_argument(
                        "Latest index must be between 0 and 5");
                }

                latestIndex = value[0] - '0';
            }
            else {
                throw std::invalid_argument(
                    "Invalid command-line argument");
            }
        }

        if (api.empty()) {
            throw std::invalid_argument(
                "Missing --IP argument");
        }

        // Connect to Wesley's HTTP API.
        const auto address = parseAddress(api);

        transport::http::HttpClient client(
            address.host, address.port);

        const auto response = client.get("/gloves");

        // No complete glove state is available.
        if (response.status == 204) {
            std::cout << "NULL\n";
            return 0;
        }

        if (response.status != 200) {
            throw std::runtime_error(
                "HTTP status: " +
                std::to_string(response.status));
        }

        // Parse the current glove snapshot.
        const auto data = json::parse(response.body);

        const auto& indexValue = data.at("index");

        if (!indexValue.is_number_integer() ||
            indexValue < 0 || indexValue > 4) {
            throw std::runtime_error("Invalid sample index");
        }

        const int index = indexValue.get<int>();
        const auto state = parseFingerState(data);

        // Skip an index that Eduardo already processed.
        if (index == latestIndex) {
            std::cout << "NULL\n";
            return 0;
        }

        // Recognize the current finger combination.
        const auto result = recognition::detectChord(state);

        if (!result.has_value()) {
            std::cout << "NULL\n";
            return 0;
        }

        // Return the index and decoded text without quotes.
        // A space chord produces two spaces after the index.
        std::cout << index << ' ' << result.value() << '\n';

        return 0;
    }
    catch (const std::exception& error) {
        std::cerr << "Recognition error: "
                  << error.what() << '\n';

        return 1;
    }
}
