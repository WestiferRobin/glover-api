#ifndef GLOVER_TRANSPORT_TCP_FRAMING_HPP
#define GLOVER_TRANSPORT_TCP_FRAMING_HPP
#include <functional>
#include <string>
#include <string_view>
namespace transport::tcp {

class LineFramer {
    std::string pending;

public:
    void consume(std::string_view bytes, const std::function<void(const std::string&)>& onMessage);
    void finish() const;
};
} // namespace transport::tcp

#endif // GLOVER_TRANSPORT_TCP_FRAMING_HPP
