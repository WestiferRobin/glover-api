#include <recognition/chord_detector.hpp>
#include <mock.hpp>
#include <iostream>
#include <cassert>

int main() {

    // Expected decoded words from Wesley's mock samples.
    const std::array<std::string, 5> expected = {
        "I", "you", "we", "that", " "
    };

    const auto& samples = mock::mockSamples();

    // Test each mock finger combination.
    for (std::size_t i = 0; i < samples.size(); ++i) {

        std::array<bool, glove::PAIR_FINGER_COUNT> state{};

        // Combine the left and right finger states.
        for (std::size_t j = 0; j < glove::FINGER_COUNT; ++j) {
            state[j] = samples[i].left[j];
            state[j + glove::FINGER_COUNT] = samples[i].right[j];
        }

        auto result = recognition::detectChord(state);

        assert(result.has_value());
        assert(result.value() == expected[i]);

        std::cout << "Test " << i + 1 << " PASSED: "
                  << recognition::stateToPattern(state)
                  << " -> "
                  << (result.value() == " " ? "[Space]" : result.value())
                  << '\n';
    }

    // Test an unrecognized chord.
    std::array<bool, glove::PAIR_FINGER_COUNT> unknownState{};

    auto unknownResult = recognition::detectChord(unknownState);

    assert(!unknownResult.has_value());

    std::cout << "Test 6 PASSED: Unrecognized chord\n";
    std::cout << "\nAll chord recognition tests passed!\n";

    return 0;
}
