#include "platform/UdpPeer.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <string>

namespace retroz::platform {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
using SocketLength = int;
constexpr Socket kInvalid = INVALID_SOCKET;
using BufferLength = int;
#else
using Socket = int;
using SocketLength = socklen_t;
constexpr Socket kInvalid = -1;
using BufferLength = std::size_t;
#endif

} // namespace

struct UdpPeer::Impl {
    Socket socket = kInvalid;
    sockaddr_in sender{};
    bool sawSender = false;
    bool pinned = false;
#ifdef _WIN32
    WSADATA data{};
    const bool initialized = WSAStartup(MAKEWORD(2, 2), &data) == 0;
    ~Impl() {
        if (initialized) WSACleanup();
    }
#endif

    bool open() {
#ifdef _WIN32
        if (!initialized) return false;
#endif
        socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket == kInvalid) return false;
#ifdef _WIN32
        u_long nonblocking = 1;
        return ioctlsocket(socket, FIONBIO, &nonblocking) == 0;
#else
        return fcntl(socket, F_SETFD, FD_CLOEXEC) == 0 &&
               fcntl(socket, F_SETFL, O_NONBLOCK) == 0;
#endif
    }
};

UdpPeer::UdpPeer() : impl_(std::make_unique<Impl>()) {}
UdpPeer::~UdpPeer() { close(); }

void UdpPeer::close() {
    auto& s = *impl_;
    if (s.socket != kInvalid) {
#ifdef _WIN32
        closesocket(s.socket);
#else
        ::close(s.socket);
#endif
    }
    s.socket = kInvalid;
    s.sawSender = false;
    s.pinned = false;
}

std::string UdpPeer::listen(std::uint16_t port) {
    close();
    auto& s = *impl_;
    if (!s.open()) {
        close();
        return "COULD NOT OPEN A NETPLAY SOCKET.";
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s.socket, reinterpret_cast<const sockaddr*>(&address),
             static_cast<SocketLength>(sizeof(address))) != 0) {
        close();
        return "COULD NOT LISTEN ON THAT PORT.";
    }
    return {};
}

std::string UdpPeer::join(std::string_view host, std::uint16_t port) {
    close();
    auto& s = *impl_;
    if (!s.open()) {
        close();
        return "COULD NOT OPEN A NETPLAY SOCKET.";
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* addresses = nullptr;
    const auto name = std::string(host);
    const auto service = std::to_string(port);
    if (getaddrinfo(name.c_str(), service.c_str(), &hints, &addresses) != 0 || !addresses) {
        close();
        return "COULD NOT FIND THAT ADDRESS.";
    }
    const int result = connect(s.socket, addresses->ai_addr,
                               static_cast<SocketLength>(addresses->ai_addrlen));
    freeaddrinfo(addresses);
    if (result != 0) {
        close();
        return "COULD NOT CONNECT TO THAT ADDRESS.";
    }
    s.pinned = true;
    return {};
}

std::uint16_t UdpPeer::localPort() const {
    sockaddr_in address{};
    auto size = static_cast<SocketLength>(sizeof(address));
    if (getsockname(impl_->socket, reinterpret_cast<sockaddr*>(&address), &size) != 0) return 0;
    return ntohs(address.sin_port);
}

bool UdpPeer::pinSender() {
    auto& s = *impl_;
    if (s.pinned) return true;
    s.pinned = s.sawSender &&
               connect(s.socket, reinterpret_cast<const sockaddr*>(&s.sender),
                       static_cast<SocketLength>(sizeof(s.sender))) == 0;
    return s.pinned;
}

std::size_t UdpPeer::receive(std::span<std::uint8_t> data) {
    auto& s = *impl_;
    auto size = static_cast<SocketLength>(sizeof(s.sender));
    const auto count = recvfrom(s.socket, reinterpret_cast<char*>(data.data()),
                                static_cast<BufferLength>(data.size()), 0,
                                reinterpret_cast<sockaddr*>(&s.sender), &size);
    if (count <= 0) return 0;
    s.sawSender = true;
    return static_cast<std::size_t>(count);
}

void UdpPeer::send(std::span<const std::uint8_t> data) {
    auto& s = *impl_;
    const auto* bytes = reinterpret_cast<const char*>(data.data());
    const auto size = static_cast<BufferLength>(data.size());
    if (s.pinned)
        ::send(s.socket, bytes, size, 0);
    else if (s.sawSender)
        sendto(s.socket, bytes, size, 0, reinterpret_cast<const sockaddr*>(&s.sender),
               static_cast<SocketLength>(sizeof(s.sender)));
}

} // namespace retroz::platform
