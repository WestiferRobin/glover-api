#ifndef GLOVER_CHORD_PROCESSOR_HPP
#define GLOVER_CHORD_PROCESSOR_HPP

#include <recognition/chord_detector.hpp>
#include <chrono>

namespace recognition {

class ChordProcessor {
private:
    using Clock = std::chrono::steady_clock;

    std::string candidatePattern;
    std::string lastEmittedPattern;

    Clock::time_point candidateSince{};

    std::chrono::milliseconds debounceDuration;

public:
    explicit ChordProcessor(
        std::chrono::milliseconds debounce =
            std::chrono::milliseconds(100));

    // Process an incoming finger state.
    std::optional<std::string> process(
        const std::array<bool, glove::PAIR_FINGER_COUNT>& state,
        Clock::time_point now = Clock::now());

    // Reset the recognition state.
    void reset();
};

}

#endif // GLOVER_CHORD_PROCESSOR_HPP
