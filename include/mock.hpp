#ifndef GLOVER_MOCK_HPP
#define GLOVER_MOCK_HPP

#include <glove/pair.hpp>

#include <array>
#include <iosfwd>

namespace mock {

struct MockSample {
    std::array<bool, ::glove::FINGER_COUNT> left;
    std::array<bool, ::glove::FINGER_COUNT> right;
};

const std::array<MockSample, 5>& mockSamples();
void printMockState(std::ostream& output,
                    const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state);

// Emit the five original logical state snapshots to stdout.
void runMock();

} // namespace mock

#endif // GLOVER_MOCK_HPP
