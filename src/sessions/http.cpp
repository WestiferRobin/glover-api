#include <sessions/http.hpp>

#include <algorithm>
#include <stdexcept>

namespace sessions {
namespace {
::glove::Hand opposite(::glove::Hand hand) {
    return hand == ::glove::Hand::Left ? ::glove::Hand::Right : ::glove::Hand::Left;
}

void advance(std::optional<std::size_t>& latest, std::size_t index) {
    if (!latest || index > *latest) {
        latest = index;
    }
}

HttpSlot combinedSlot(::glove::Hand primaryHand,
                      const std::array<bool, ::glove::FINGER_COUNT>& left,
                      const std::array<bool, ::glove::FINGER_COUNT>& right) {
    std::array<bool, ::glove::PAIR_FINGER_COUNT> state{};
    std::copy(left.begin(), left.end(), state.begin());
    std::copy(right.begin(), right.end(), state.begin() + ::glove::FINGER_COUNT);
    return {::glove::HandState{primaryHand, primaryHand == ::glove::Hand::Left ? left : right},
            ::glove::HandState{opposite(primaryHand),
                               primaryHand == ::glove::Hand::Left ? right : left},
            state};
}

} // namespace

HttpSession::HttpSession(::nodes::HttpSubmissionMode submission, std::chrono::milliseconds timeout,
                         bool stayOpen, bool stream)
    : submission(submission), stayOpen(stayOpen), stream(stream) {
    if (!stream) {
        deadline = std::chrono::steady_clock::now() + timeout;
    }
}

// Return owned values; no reference into the session survives the lock.
std::optional<HttpSnapshot> HttpSession::snapshot(std::optional<::glove::GloveRole> role) {
    std::lock_guard lock(mutex);
    const auto index = !role                                  ? latestComplete
                       : *role == ::glove::GloveRole::Primary ? latestPrimary
                                                              : latestSecondary;
    if (!index) {
        return {};
    }
    return HttpSnapshot{*index, slots[*index]};
}

// Input has passed JSON validation. nullptr means accepted; otherwise the
// returned diagnostic describes a conflict. Checks and mutation share a lock.
const char* HttpSession::apply(const ::codec::json::Submission& input) {
    std::lock_guard lock(mutex);
    if (!stream && !complete && std::chrono::steady_clock::now() >= deadline) {
        failed = true;
    }
    if (failed || stopped) {
        return "Session is closed";
    }
    if (input.combined != (submission == ::nodes::HttpSubmissionMode::Combined)) {
        return "Submission mode conflict";
    }
    const auto mapping =
        input.role == ::glove::GloveRole::Primary ? input.hand : opposite(input.hand);
    if (primaryHand && *primaryHand != mapping) {
        return "Role-to-hand mapping conflict";
    }
    if (stream) {
        const auto replacement = combinedSlot(mapping, input.left, input.right);
        // Latest committed valid arrival replaces all prior state atomically.
        // Index 4 stays visible until replacement; repeats/skips/backwards
        // arrivals also replace. This provisional policy does not establish age.
        slots = {};
        slots[input.index] = replacement;
        primaryHand = mapping;
        latestPrimary = latestSecondary = latestComplete = input.index;
        return nullptr;
    }
    return applyFinite(input, mapping);
}

// Caller holds mutex and has checked the session mode and hand mapping.
const char* HttpSession::applyFinite(const ::codec::json::Submission& input,
                                     ::glove::Hand mapping) {
    auto& slot = slots.at(input.index);
    const bool duplicate =
        input.combined ? slot.complete.has_value()
                       : (input.role == ::glove::GloveRole::Primary ? slot.primary.has_value()
                                                                    : slot.secondary.has_value());
    if (duplicate) {
        return "Duplicate sample";
    }
    primaryHand = mapping;
    if (input.combined) {
        slot = combinedSlot(mapping, input.left, input.right);
        advance(latestPrimary, input.index);
        advance(latestSecondary, input.index);
    } else {
        if (input.role == ::glove::GloveRole::Primary) {
            slot.primary = ::glove::HandState{input.hand, input.fingers};
            advance(latestPrimary, input.index);
        } else {
            slot.secondary = ::glove::HandState{input.hand, input.fingers};
            advance(latestSecondary, input.index);
        }
        if (slot.primary && slot.secondary) {
            const auto& left =
                mapping == ::glove::Hand::Left ? slot.primary->state : slot.secondary->state;
            const auto& right =
                mapping == ::glove::Hand::Right ? slot.primary->state : slot.secondary->state;
            slot = combinedSlot(mapping, left, right);
        }
    }
    if (slot.complete) {
        advance(latestComplete, input.index);
    }
    complete = std::all_of(slots.begin(), slots.end(),
                           [](const auto& entry) { return entry.complete.has_value(); });
    changed.notify_one();
    return nullptr;
}

namespace detail {
// Glove HTTP request interpretation; independent of JSON payload conversion.
namespace {
std::string trim(std::string value) {
    const auto first = value.find_first_not_of(" \t");
    if (first == std::string::npos) {
        return {};
    }
    return value.substr(first, value.find_last_not_of(" \t") - first + 1);
}
std::string decode(const std::string& value) {
    std::string result;
    auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + 10;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + 10;
        }
        return -1;
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
        if (value[i] == '%') {
            if (i + 2 >= value.size() || hex(value[i + 1]) < 0 || hex(value[i + 2]) < 0) {
                throw std::invalid_argument("Malformed query encoding");
            }
            result += static_cast<char>(hex(value[i + 1]) * 16 + hex(value[i + 2]));
            i += 2;
        } else {
            result += value[i] == '+' ? ' ' : value[i];
        }
    }
    return result;
}
} // namespace

bool isJsonContentType(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 'a' - 'A') : static_cast<char>(c);
    });
    const auto separator = value.find(';');
    if (trim(value.substr(0, separator)) != "application/json") {
        return false;
    }
    if (separator == std::string::npos) {
        return true;
    }
    auto parameter = trim(value.substr(separator + 1));
    const auto equals = parameter.find('=');
    if (equals == std::string::npos || trim(parameter.substr(0, equals)) != "charset") {
        return false;
    }
    auto charset = trim(parameter.substr(equals + 1));
    return charset == "utf-8" || charset == "\"utf-8\"";
}
std::optional<::glove::GloveRole> roleFilter(const std::string& target) {
    const auto question = target.find('?');
    if (question == std::string::npos) {
        return {};
    }
    const auto query = target.substr(question + 1);
    const auto equals = query.find('=');
    if (query.find('&') != std::string::npos || equals == std::string::npos ||
        decode(query.substr(0, equals)) != "role") {
        throw std::invalid_argument("Expected exactly one role filter");
    }
    const auto role = decode(query.substr(equals + 1));
    if (role == "primary") {
        return ::glove::GloveRole::Primary;
    }
    if (role == "secondary") {
        return ::glove::GloveRole::Secondary;
    }
    throw std::invalid_argument("Invalid role filter");
}
} // namespace detail
} // namespace sessions
