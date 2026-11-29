#ifndef GLOVER_CODEC_GLOVE_TEXT_HPP
#define GLOVER_CODEC_GLOVE_TEXT_HPP

#include <glove/glove.hpp>
#include <glove/pair.hpp>

#include <array>
#include <string>
#include <string_view>

// Payload only: TCP callers append LF, and TCP framing removes it on receipt.
// UDP carries these payloads inside its indexed envelope, without LF.
namespace codec::text {

std::string serializeState(const std::array<bool, ::glove::PAIR_FINGER_COUNT>& state);
std::array<bool, ::glove::PAIR_FINGER_COUNT> parseState(std::string_view payload);
std::string serializeHandState(const ::glove::HandState& sample);
::glove::HandState parseHandState(std::string_view payload);

} // namespace codec::text

#endif // GLOVER_CODEC_GLOVE_TEXT_HPP
