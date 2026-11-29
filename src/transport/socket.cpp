#include <transport/socket.hpp>

#include <unistd.h>

namespace transport {

Socket::Socket(int descriptor) noexcept : fd(descriptor) {}

Socket::~Socket() {
    if (fd >= 0) {
        ::close(fd);
    }
}

int Socket::get() const noexcept {
    return fd;
}

int Socket::release() noexcept {
    const int result = fd;
    fd = -1;
    return result;
}
} // namespace transport
