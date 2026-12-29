#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace retroz::platform {

// A nonblocking IPv4 datagram socket. The listener may pin the sender of the most recent
// datagram after the application has validated its handshake.
class UdpPeer {
public:
    UdpPeer();
    ~UdpPeer();
    UdpPeer(const UdpPeer&) = delete;
    UdpPeer& operator=(const UdpPeer&) = delete;

    std::string listen(std::uint16_t port);
    std::string join(std::string_view host, std::uint16_t port);
    std::uint16_t localPort() const;
    bool pinSender();
    std::size_t receive(std::span<std::uint8_t> data);
    void send(std::span<const std::uint8_t> data);
    void close();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace retroz::platform
