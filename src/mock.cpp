#include <mock.hpp>

#include <codec/glove_text.hpp>

#include <iostream>

namespace mock {

const std::array<MockSample, 5>& mockSamples() {
    static const std::array<MockSample, 5> samples{
        {{{true, false, false, false, false}, {false, false, false, false, true}},
         {{false, true, false, false, false}, {false, false, false, true, false}},
         {{false, false, true, false, false}, {false, false, true, false, false}},
         {{true, false, true, false, false}, {false, false, false, true, false}},
         {{true, true, true, true, true}, {true, true, true, true, true}}}};
    return samples;
}

void printMockState(std::ostream& output,
                    const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state) {
    output << ::codec::text::serializeState(state) << '\n';
}

void runMock() {
    ::glove::Glove leftGlove(::glove::Hand::Left, ::glove::GloveRole::Secondary);
    ::glove::Glove rightGlove(::glove::Hand::Right, ::glove::GloveRole::Primary);
    ::glove::GlovePair gloves(leftGlove, rightGlove);

    for (const auto& sample : mockSamples()) {
        gloves.setLeftState(sample.left);
        gloves.setRightState(sample.right);
        printMockState(std::cout, gloves.getState());
    }
}
} // namespace mock
