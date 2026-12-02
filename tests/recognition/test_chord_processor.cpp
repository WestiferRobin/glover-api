#include <recognition/chord_processor.hpp>
#include <iostream>
#include <cassert>
#include <chrono>

int main() {
    using namespace std::chrono;

    recognition::ChordProcessor processor(milliseconds(100));

    const auto start = steady_clock::now();

    // Finger combination for "I".
    const std::array<bool, glove::PAIR_FINGER_COUNT> chordI = {
        true, false, false, false, false,
        false, false, false, false, true
    };

    // Finger combination for "you".
    const std::array<bool, glove::PAIR_FINGER_COUNT> chordYou = {
        false, true, false, false, false,
        false, false, false, true, false
    };

    // All fingers released.
    const std::array<bool, glove::PAIR_FINGER_COUNT> released{};

    // Unknown finger combination.
    const std::array<bool, glove::PAIR_FINGER_COUNT> unknown = {
        true, false, false, false, false,
        false, false, false, false, false
    };

    // Test 1: A new chord should not immediately output.
    assert(!processor.process(chordI, start).has_value());
    std::cout << "Test 1 PASSED: Initial debounce\n";

    // Test 2: A chord held for only 50 ms is ignored.
    assert(!processor.process(
        chordI, start + milliseconds(50)).has_value());

    std::cout << "Test 2 PASSED: Short chord ignored\n";

    // Test 3: Recognize a stable chord after 100 ms.
    auto result = processor.process(
        chordI, start + milliseconds(100));

    assert(result.has_value() && result.value() == "I");

    std::cout << "Test 3 PASSED: Stable chord recognized\n";

    // Test 4: Holding a chord should not repeat it.
    assert(!processor.process(
        chordI, start + milliseconds(200)).has_value());

    std::cout << "Test 4 PASSED: Repetition prevented\n";

    // Test 5: Release all fingers and wait for stability.
    assert(!processor.process(
        released, start + milliseconds(300)).has_value());

    assert(!processor.process(
        released, start + milliseconds(400)).has_value());

    std::cout << "Test 5 PASSED: Stable finger release\n";

    // Test 6: Recognize the same chord again after release.
    assert(!processor.process(
        chordI, start + milliseconds(500)).has_value());

    result = processor.process(
        chordI, start + milliseconds(600));

    assert(result.has_value() && result.value() == "I");

    std::cout << "Test 6 PASSED: Chord recognized again\n";

    // Test 7: Transition to a different valid chord.
    assert(!processor.process(
        chordYou, start + milliseconds(700)).has_value());

    result = processor.process(
        chordYou, start + milliseconds(800));

    assert(result.has_value() && result.value() == "you");

    std::cout << "Test 7 PASSED: Different chord recognized\n";

    // Test 8: Ignore unknown finger combinations.
    assert(!processor.process(
        unknown, start + milliseconds(900)).has_value());

    assert(!processor.process(
        unknown, start + milliseconds(1000)).has_value());

    std::cout << "Test 8 PASSED: Unknown chord ignored\n";

    // Test 9: Reset the processor.
    processor.reset();

    assert(!processor.process(
        chordYou, start + milliseconds(1100)).has_value());

    result = processor.process(
        chordYou, start + milliseconds(1200));

    assert(result.has_value() && result.value() == "you");

    std::cout << "Test 9 PASSED: Processor reset\n";

    std::cout << "\nAll chord processor tests passed!\n";

    return 0;
}
