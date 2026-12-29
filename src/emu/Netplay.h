#pragma once

#include "emu/Rollback.h"
#include "platform/UdpPeer.h"

#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <string_view>

namespace retroz::emu {

class Session;

class Netplay {
public:
    using Clock = std::chrono::steady_clock;
    static constexpr std::uint16_t kPort = 46920;

    explicit Netplay(Session& session);
    ~Netplay();

    std::string host(std::uint16_t port, unsigned delay);
    std::string join(std::string_view address, unsigned delay);
    void stop(std::string_view status = "NETPLAY DISCONNECTED.");
    bool tick(std::uint16_t buttons, bool runFrame, Clock::time_point now = Clock::now());
    bool active() const { return rollback_ != nullptr; }
    bool connected() const { return connected_; }
    const std::string& status() const { return status_; }
    std::uint16_t port() const { return socket_.localPort(); }
    std::uint32_t position() const;
    std::uint32_t confirmed() const;
    std::size_t corrections() const;

    static std::string eligibility(Session& session);

private:
    struct Identity {
        std::uint64_t game = 0, core = 0, version = 0, options = 0, start = 0;
    };

    std::string prepare(unsigned delay, bool hosting);
    void receive(std::span<const std::uint8_t> packet, Clock::time_point now);
    void send();

    Session& session_;
    platform::UdpPeer socket_;
    std::unique_ptr<Rollback> rollback_;
    Identity identity_{};
    Clock::time_point lastSend_{}, lastReceive_{}, started_{};
    std::uint64_t token_ = 0, peerToken_ = 0;
    bool hosting_ = false, connected_ = false;
    std::string status_ = "DIRECT TWO-PLAYER CONNECTION.";
};

} // namespace retroz::emu
