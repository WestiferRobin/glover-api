#include <recognition/chord_detector.hpp>
#include <unordered_map>

namespace recognition {

    // Dictionary of supported finger combinations.
    static const std::unordered_map<std::string, std::string> chordDictionary = {
        {"1000000001", "I"},
        {"0100000010", "you"},
        {"0010000100", "we"},
        {"0001001000", "they"},
        {"0000110000", "it"},
        {"1100000001", "this"},
        {"1010000010", "that"},
        {"1001000100", "can"},
        {"1000110000", "will"},
        {"0110000001", "is"},
        {"0101000010", "not"},
        {"0100110000", "and"},
        {"0011000001", "help"},
        {"0010110000", "make"},
        {"0010001010", "test"},
        {"0001100001", "use"},
        {"0001001100", "work"},
        {"1110000001", "project"},
        {"1101000010", "system"},
        {"1100110000", "now"},
        {"1111111111", " "}
    };

    // Convert Boolean finger states into a string pattern.
    std::string stateToPattern(
        const std::array<bool, glove::PAIR_FINGER_COUNT>& state) {

        std::string pattern;
        pattern.reserve(glove::PAIR_FINGER_COUNT);

        for (bool finger : state) {
            pattern += finger ? '1' : '0';
        }

        return pattern;
    }

    // Find the word associated with the finger pattern.
    std::optional<std::string> detectChord(
        const std::array<bool, glove::PAIR_FINGER_COUNT>& state) {

        std::string pattern = stateToPattern(state);

        auto result = chordDictionary.find(pattern);

        if (result != chordDictionary.end()) {
            return result->second;
        }

        // No matching chord was found.
        return std::nullopt;
    }

}
