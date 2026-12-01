#include <codec/glove_json.hpp>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace codec::json {
namespace {
using Json = nlohmann::json;
std::array<bool, ::glove::FINGER_COUNT> fingers(const Json& value) {
    if (!value.is_array() || value.size() != ::glove::FINGER_COUNT) {
        throw std::invalid_argument("Expected five integer finger values");
    }
    std::array<bool, ::glove::FINGER_COUNT> result{};
    for (std::size_t i = 0; i < result.size(); ++i) {
        if (!value[i].is_number_integer() || (value[i] != 0 && value[i] != 1)) {
            throw std::invalid_argument("Finger values must be integers 0 or 1");
        }
        result[i] = value[i] == 1;
    }
    return result;
}
Json bits(const std::array<bool, ::glove::FINGER_COUNT>& state) {
    auto result = Json::array();
    for (bool bit : state) {
        result.push_back(bit ? 1 : 0);
    }
    return result;
}
Json combinedObject(std::size_t index, const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state) {
    std::array<bool, ::glove::FINGER_COUNT> left{}, right{};
    std::copy_n(state.begin(), ::glove::FINGER_COUNT, left.begin());
    std::copy_n(state.begin() + ::glove::FINGER_COUNT, ::glove::FINGER_COUNT, right.begin());
    return Json{{"index", index}, {"left", bits(left)}, {"right", bits(right)}};
}
} // namespace

Submission parse(const std::string& body) {
    try {
        std::set<std::string> keys;
        auto json = Json::parse(body, [&](int depth, Json::parse_event_t event, Json& value) {
            if (depth > 2) {
                throw std::invalid_argument("Nested JSON is unsupported");
            }
            if (event == Json::parse_event_t::key &&
                !keys.insert(value.get<std::string>()).second) {
                throw std::invalid_argument("Duplicate JSON key");
            }
            return true;
        });
        if (!json.is_object()) {
            throw std::invalid_argument("Expected a JSON object");
        }
        const bool combined = !json.contains("fingers");
        const std::set<std::string> expected =
            combined ? std::set<std::string>{"role", "hand", "index", "left", "right"}
                     : std::set<std::string>{"role", "hand", "index", "fingers"};
        if (keys != expected) {
            throw std::invalid_argument("Missing, unknown or mixed fields");
        }
        if (json["role"] != "primary" && json["role"] != "secondary") {
            throw std::invalid_argument("Invalid role");
        }
        if (json["hand"] != "left" && json["hand"] != "right") {
            throw std::invalid_argument("Invalid physical hand");
        }
        const auto& index = json["index"];
        if (!index.is_number_integer() || index < 0 || index > 4) {
            throw std::invalid_argument("Index must be an integer from 0 to 4");
        }
        Submission result{json["role"] == "primary" ? ::glove::GloveRole::Primary
                                                    : ::glove::GloveRole::Secondary,
                          json["hand"] == "left" ? ::glove::Hand::Left : ::glove::Hand::Right,
                          index.get<std::size_t>(), combined};
        if (combined) {
            if (result.role != ::glove::GloveRole::Primary) {
                throw std::invalid_argument("Combined submissions require Primary role");
            }
            result.left = fingers(json["left"]);
            result.right = fingers(json["right"]);
        } else {
            result.fingers = fingers(json["fingers"]);
        }
        return result;
    } catch (const Json::exception&) {
        throw std::invalid_argument("Invalid JSON submission");
    }
}
std::string individual(::glove::GloveRole role, ::glove::Hand hand, std::size_t index,
                       const std::array<bool, ::glove::FINGER_COUNT>& state) {
    return Json{{"role", role == ::glove::GloveRole::Primary ? "primary" : "secondary"},
                {"hand", hand == ::glove::Hand::Left ? "left" : "right"},
                {"index", index},
                {"fingers", bits(state)}}
        .dump();
}
std::string combined(std::size_t index, const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state) {
    return combinedObject(index, state).dump();
}
std::string combinedSubmission(::glove::Hand primaryHand, std::size_t index,
                               const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state) {
    if ((primaryHand != ::glove::Hand::Left && primaryHand != ::glove::Hand::Right) || index > 4) {
        throw std::invalid_argument("Invalid combined submission hand or index");
    }
    auto result = combinedObject(index, state);
    result["role"] = "primary";
    result["hand"] = primaryHand == ::glove::Hand::Left ? "left" : "right";
    return result.dump();
}

} // namespace codec::json
