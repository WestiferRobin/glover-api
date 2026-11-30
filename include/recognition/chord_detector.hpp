#ifndef GLOVER_CHORD_DETECTOR_HPP
#define GLOVER_CHORD_DETECTOR_HPP

#include <array>
#include <string>
#include <optional>
#include <glove/pair.hpp>

namespace recognition {

    // Convert the combined finger state into a chord pattern.
    std::string stateToPattern(
        const std::array<bool, glove::PAIR_FINGER_COUNT>& state);

    // Translate a finger state into a word.
    // Returns std::nullopt if the chord is not recognized.
    std::optional<std::string> detectChord(
        const std::array<bool, glove::PAIR_FINGER_COUNT>& state);

}

#endif // GLOVER_CHORD_DETECTOR_HPP
