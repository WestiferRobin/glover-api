#ifndef GLOVER_SESSIONS_HTTP_HPP
#define GLOVER_SESSIONS_HTTP_HPP

#include <codec/glove_json.hpp>
#include <glove/glove.hpp>
#include <glove/pair.hpp>
#include <nodes/network.hpp>

#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <mutex>
#include <optional>
#include <string>

namespace sessions {
// HTTP indices are independent of finger count and desktop fixtures.
inline constexpr std::size_t HTTP_SAMPLE_COUNT = 5;
struct HttpSlot {
    std::optional<::glove::HandState> primary, secondary;
    std::optional<std::array<bool, ::glove::PAIR_FINGER_COUNT>> complete;
};

struct HttpSnapshot {
    std::size_t index;
    HttpSlot slot;
};

struct HttpSession {
    const ::nodes::HttpSubmissionMode submission;
    const bool stayOpen;
    const bool stream;
    // Client lifecycle coordination uses this same mutex; no second state lock.
    // Mutable fields are internal application state, not a transport interface.
    std::mutex mutex;
    std::condition_variable changed;
    std::array<HttpSlot, HTTP_SAMPLE_COUNT> slots{};
    std::optional<::glove::Hand> primaryHand;
    std::optional<std::size_t> latestPrimary, latestSecondary, latestComplete;
    bool complete = false, failed = false, stopped = false;
    bool serverDone = false;
    std::exception_ptr serverError;
    std::chrono::steady_clock::time_point deadline;

    HttpSession(::nodes::HttpSubmissionMode submission, std::chrono::milliseconds timeout,
                bool stayOpen, bool stream);
    // Owned snapshots; no reference survives the lock.
    std::optional<HttpSnapshot> snapshot(std::optional<::glove::GloveRole> role);
    // Validated JSON input; compatibility checks and mutation share one lock.
    const char* apply(const ::codec::json::Submission& input);

private:
    // Caller holds mutex and has checked mode and hand mapping.
    const char* applyFinite(const ::codec::json::Submission& input, ::glove::Hand mapping);
};

namespace detail {
// HTTP application policy, exposed here for direct unit coverage.
bool isJsonContentType(std::string value);
std::optional<::glove::GloveRole> roleFilter(const std::string& target);
} // namespace detail
} // namespace sessions

#endif // GLOVER_SESSIONS_HTTP_HPP
