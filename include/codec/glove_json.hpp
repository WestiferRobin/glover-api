#ifndef GLOVER_CODEC_GLOVE_JSON_HPP
#define GLOVER_CODEC_GLOVE_JSON_HPP

#include <glove/glove.hpp>
#include <glove/pair.hpp>

#include <array>
#include <cstddef>
#include <string>

namespace codec::json {
struct Submission {
    ::glove::GloveRole role;
    ::glove::Hand hand;
    std::size_t index;
    bool combined;
    std::array<bool, ::glove::FINGER_COUNT> fingers{}, left{}, right{};
};

// JSON payload operations. Parsing validates external submissions.
Submission parse(const std::string& body);

// Encoders require valid roles/hands and index 0..4 from their callers.
// individual() and combined() trust those preconditions; combinedSubmission()
// additionally rejects an invalid hand or index, preserving its existing API.
std::string individual(::glove::GloveRole role, ::glove::Hand hand, std::size_t index,
                       const std::array<bool, ::glove::FINGER_COUNT>& fingers);
std::string combined(std::size_t index, const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state);
std::string combinedSubmission(::glove::Hand primaryHand, std::size_t index,
                               const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state);

} // namespace codec::json

#endif // GLOVER_CODEC_GLOVE_JSON_HPP
