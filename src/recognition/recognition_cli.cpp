#include <recognition/chord_processor.hpp>
#include <glove/glove.hpp>
#include <glove/pair.hpp>
#include <mock.hpp>

#include <iostream>
#include <chrono>

int main() {
    using namespace std::chrono;

    // Initialize the left and right gloves.
    glove::Glove leftGlove(glove::Hand::Left, glove::GloveRole::Secondary);
    glove::Glove rightGlove(glove::Hand::Right, glove::GloveRole::Primary);

    glove::GlovePair gloves(leftGlove, rightGlove);

    // Initialize recognition with a 100 ms debounce.
    recognition::ChordProcessor processor(milliseconds(100));

    // Simulated timestamps for mock testing.
    auto now = steady_clock::now();

    // Process each mock finger combination.
    for (const auto& sample : mock::mockSamples()) {

        gloves.setLeftState(sample.left);
        gloves.setRightState(sample.right);

        const auto state = gloves.getState();

        // Simulate holding the chord for 200 ms.
        for (int elapsed = 0; elapsed <= 200; elapsed += 50) {

            const auto result = processor.process(state, now);

            // Output only recognized and stable chords.
            if (result.has_value()) {
                std::cout << '"' << result.value() << '"'
                          << '\n';
            }

            now += milliseconds(50);
        }
    }

    return 0;
}
