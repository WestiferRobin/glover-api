#include "test_support.hpp"
#include <glove/pair.hpp>

void test::pair(Runner& runner) {
    using State = std::array<bool, ::glove::FINGER_COUNT>;
    using Combined = std::array<bool, ::glove::PAIR_FINGER_COUNT>;
    for (::glove::GloveRole leftRole : {::glove::GloveRole::Primary, ::glove::GloveRole::Secondary}) {
        const auto rightRole = leftRole == ::glove::GloveRole::Primary ? ::glove::GloveRole::Secondary : ::glove::GloveRole::Primary;
        runner.run("GlovePair_LeftFirstRegardlessOfRole_" + show(leftRole), [=] {
            ::glove::Glove left(::glove::Hand::Left, leftRole), right(::glove::Hand::Right, rightRole);
            left.setFinger(::glove::Finger::Pinky, true);
            left.setFinger(::glove::Finger::Index, true);
            right.setFinger(::glove::Finger::Thumb, true);
            right.setFinger(::glove::Finger::Ring, true);
            ::glove::GlovePair pair(left, right);
            equal(pair.getLeftState(), (State{true,false,false,true,false}));
            equal(pair.getRightState(), (State{true,false,false,true,false}));
            equal(pair.getState(), (Combined{true,false,false,true,false,true,false,false,true,false}));
            left.setState(State{});
            right.setState(State{});
            equal(pair.getState(), (Combined{true,false,false,true,false,true,false,false,true,false}));
        });
        runner.run("GlovePair_IndependentUpdatesAndSnapshots_" + show(leftRole), [=] {
            ::glove::GlovePair pair(::glove::Glove(::glove::Hand::Left,leftRole), ::glove::Glove(::glove::Hand::Right,rightRole));
            equal(pair.getState(), Combined{});
            pair.setLeftState(State{true,false,true,false,false});
            equal(pair.getRightState(), State{});
            pair.setRightState(State{false,true,false,false,true});
            const Combined expected{true,false,true,false,false,false,true,false,false,true};
            equal(pair.getState(), expected);
            auto snapshot = pair.getState();
            snapshot.fill(false);
            auto left = pair.getLeftState(); left.fill(false);
            auto right = pair.getRightState(); right.fill(false);
            equal(pair.getState(), expected);
            auto copy = pair;
            copy.setLeftState(State{});
            equal(pair.getState(), expected);
            pair.setLeftState(State{});
            equal(pair.getRightState(), (State{false,true,false,false,true}));
            pair.setRightState(State{});
            equal(pair.getState(), Combined{});
        });
    }
    for (auto hands : {std::pair{::glove::Hand::Left,::glove::Hand::Left}, std::pair{::glove::Hand::Right,::glove::Hand::Right},
                       std::pair{::glove::Hand::Right,::glove::Hand::Left}}) {
        runner.run("GlovePair_InvalidHands_" + show(hands.first) + "_" + show(hands.second), [=] {
            throws<std::invalid_argument>([=] {
                ::glove::GlovePair pair(::glove::Glove(hands.first,::glove::GloveRole::Primary), ::glove::Glove(hands.second,::glove::GloveRole::Secondary));
            });
        });
    }
    for (::glove::GloveRole role : {::glove::GloveRole::Primary, ::glove::GloveRole::Secondary}) {
        runner.run("GlovePair_RejectsSameRole_" + show(role), [=] {
            throws<std::invalid_argument>([=] {
                ::glove::GlovePair pair(::glove::Glove(::glove::Hand::Left,role), ::glove::Glove(::glove::Hand::Right,role));
            });
        });
    }
}
