#ifndef GLOVER_TRANSPORT_SOCKET_HPP
#define GLOVER_TRANSPORT_SOCKET_HPP
namespace transport {

class Socket {
    int fd;

public:
    explicit Socket(int descriptor) noexcept;
    ~Socket();
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;
    int get() const noexcept;
    int release() noexcept;
};
} // namespace transport

#endif // GLOVER_TRANSPORT_SOCKET_HPP
