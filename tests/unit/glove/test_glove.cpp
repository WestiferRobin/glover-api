#include "test_support.hpp"
#include <glove/glove.hpp>
#include <limits>

void test::glove(Runner& runner) {
    using State = std::array<bool, ::glove::FINGER_COUNT>;
    for (::glove::Hand hand : {::glove::Hand::Left, ::glove::Hand::Right}) {
        for (::glove::GloveRole role : {::glove::GloveRole::Primary, ::glove::GloveRole::Secondary}) {
            runner.run("Glove_Construction_" + show(hand) + "_" + show(role), [=] {
                ::glove::Glove glove(hand, role);
                equal(glove.getHand(), hand);
                equal(glove.getRole(), role);
                equal(glove.getState(), State{});
            });
        }
        for (std::size_t finger = 0; finger < ::glove::FINGER_COUNT; ++finger) {
            runner.run("Glove_AnatomicalFinger_" + show(hand) + "_" + show(finger), [=] {
                ::glove::Glove glove(hand, ::glove::GloveRole::Primary);
                glove.setFinger(static_cast<::glove::Finger>(finger), true);
                State expected{};
                expected[hand == ::glove::Hand::Left ? finger : 4 - finger] = true;
                equal(glove.getState(), expected);
                for (std::size_t other = 0; other < ::glove::FINGER_COUNT; ++other)
                    equal(glove.getFinger(static_cast<::glove::Finger>(other)), other == finger);
                glove.setFinger(static_cast<::glove::Finger>(finger), false);
                equal(glove.getState(), State{});
            });
        }
        runner.run("Glove_StateReplacementAndCopies_" + show(hand), [=] {
            ::glove::Glove glove(hand, ::glove::GloveRole::Secondary);
            State input{true, false, false, true, false};
            glove.setState(input);
            input.fill(false);
            equal(glove.getState(), (State{true, false, false, true, false}));
            auto snapshot = glove.getState();
            snapshot.fill(true);
            equal(glove.getState(), (State{true, false, false, true, false}));
            ::glove::Glove copy = glove;
            copy.setState(State{});
            equal(glove.getState(), (State{true, false, false, true, false}));
            glove.setState(State{false, true, false, false, true});
            equal(glove.getState(), (State{false, true, false, false, true}));
            for (std::size_t i = 0; i < ::glove::FINGER_COUNT; ++i) {
                const State expected{false, true, false, false, true};
                equal(glove.getFinger(static_cast<::glove::Finger>(i)), expected[hand == ::glove::Hand::Left ? i : 4-i]);
            }
        });
        for (auto invalid : {::glove::FINGER_COUNT, std::numeric_limits<std::size_t>::max()}) {
            runner.run("Glove_InvalidFinger_" + show(hand) + "_" + show(invalid), [=] {
                ::glove::Glove glove(hand, ::glove::GloveRole::Primary);
                throws<std::out_of_range>([&] { glove.setFinger(static_cast<::glove::Finger>(invalid), true); });
                throws<std::out_of_range>([&] { (void)glove.getFinger(static_cast<::glove::Finger>(invalid)); });
                equal(glove.getState(), State{});
            });
        }
    }
    for (int invalid : {-1, 2, 99}) {
        runner.run("Glove_InvalidHand_" + show(invalid), [=] {
            throws<std::invalid_argument>([=] { ::glove::Glove glove(static_cast<::glove::Hand>(invalid), ::glove::GloveRole::Primary); });
        });
        runner.run("Glove_InvalidRole_" + show(invalid), [=] {
            throws<std::invalid_argument>([=] { ::glove::Glove glove(::glove::Hand::Left, static_cast<::glove::GloveRole>(invalid)); });
        });
    }
}
