#include <recognition/chord_processor.hpp>
#include <stdexcept>

namespace recognition {

ChordProcessor::ChordProcessor(
    std::chrono::milliseconds debounce)
    : debounceDuration(debounce) {

    if (debounce.count() < 0) {
        throw std::invalid_argument(
            "Debounce duration cannot be negative");
    }
}

std::optional<std::string> ChordProcessor::process(
    const std::array<bool, glove::PAIR_FINGER_COUNT>& state,
    Clock::time_point now) {

    const std::string pattern = stateToPattern(state);

    // Start timing whenever the finger state changes.
    if (pattern != candidatePattern) {
        candidatePattern = pattern;
        candidateSince = now;
    }

    // Wait until the finger state becomes stable.
    if (now - candidateSince < debounceDuration) {
        return std::nullopt;
    }

    // Releasing all fingers allows the chord to be used again.
    if (pattern == std::string(glove::PAIR_FINGER_COUNT, '0')) {
        lastEmittedPattern.clear();
        return std::nullopt;
    }

    // Prevent repeated output while holding the same chord.
    if (pattern == lastEmittedPattern) {
        return std::nullopt;
    }

    // Look up the chord in the dictionary.
    const auto result = detectChord(state);

    // Ignore unrecognized finger combinations.
    if (!result.has_value()) {
        return std::nullopt;
    }

    // Remember the recognized chord.
    lastEmittedPattern = pattern;

    return result;
}

void ChordProcessor::reset() {
    candidatePattern.clear();
    lastEmittedPattern.clear();
    candidateSince = Clock::time_point{};
}

} // namespace recognition
