#ifndef GLOVER_TRANSPORT_UDP_ENDPOINT_HPP
#define GLOVER_TRANSPORT_UDP_ENDPOINT_HPP
#include <netinet/in.h>
#include <string>
namespace transport::udp {

sockaddr_in endpoint(const std::string& address, int port);
} // namespace transport::udp

#endif // GLOVER_TRANSPORT_UDP_ENDPOINT_HPP
