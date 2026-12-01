#ifndef GLOVER_GLOVE_PAIR_HPP
#define GLOVER_GLOVE_PAIR_HPP

#include <glove/glove.hpp>

#include <array>
#include <cstddef>

namespace glove {

constexpr std::size_t PAIR_FINGER_COUNT = FINGER_COUNT * 2;

class GlovePair {
private:
    Glove leftGlove;
    Glove rightGlove;

public:
    // Owns copies; later changes to the original gloves do not update this pair.
    // Requires Left then Right, with one Primary and one Secondary role.
    // Throws std::invalid_argument for any other hand or role combination.
    GlovePair(Glove leftGlove, Glove rightGlove);

    // Return value snapshots, not detected chords or synchronized sensor samples.
    std::array<bool, FINGER_COUNT> getLeftState() const;
    std::array<bool, FINGER_COUNT> getRightState() const;
    // Concatenates left then right, without reversal or role-dependent reordering:
    // L pinky, ring, middle, index, thumb; R thumb, index, middle, ring, pinky.
    std::array<bool, PAIR_FINGER_COUNT> getState() const;

    // Update the owned hand snapshots using the hand-specific index order.
    void setLeftState(const std::array<bool, FINGER_COUNT>& state);
    void setRightState(const std::array<bool, FINGER_COUNT>& state);
};

} // namespace glove

#endif // GLOVER_GLOVE_PAIR_HPP
