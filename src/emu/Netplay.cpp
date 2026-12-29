#include "emu/Netplay.h"

#include "emu/Session.h"
#include "util/Hash.h"
#include "util/Log.h"

#include <algorithm>
#include <charconv>
#include <random>

namespace retroz::emu {
namespace {

using namespace std::chrono_literals;
constexpr std::uint32_t kMagic = 0x525a4e01; // RZN, wire version 1
constexpr std::size_t kHeader = 24;
constexpr std::uint8_t kHello = 1, kInputs = 2, kEnd = 3, kReject = 4;
constexpr std::array<std::string_view, 5> kMismatch{
    "THE GAME CHECKSUM DIFFERS.",
    "THE CORE DIFFERS.",
    "THE CORE VERSION DIFFERS.",
    "CORE OPTIONS OR DEVICES DIFFER.",
    "STARTING STATE DIFFERS. RELOAD THE SAME GAME.",
};

template <typename T>
void store(std::span<std::uint8_t> bytes, std::size_t offset, T value) {
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        const auto shift = static_cast<unsigned>((sizeof(T) - i - 1) * 8);
        bytes[offset + i] = static_cast<std::uint8_t>(value >> shift);
    }
}

template <typename T>
T read(std::span<const std::uint8_t> bytes, std::size_t offset) {
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i)
        value = static_cast<T>((value << 8u) | bytes[offset + i]);
    return value;
}

void header(std::span<std::uint8_t> packet, std::uint8_t type, std::uint64_t from,
            std::uint64_t to) {
    store(packet, 0, kMagic);
    packet[4] = type;
    store(packet, 8, from);
    store(packet, 16, to);
}

std::uint64_t textHash(std::string_view text) {
    Fnv1a64 hash;
    hash.update(text.data(), text.size());
    return hash.value();
}

std::uint64_t socketToken() {
    std::random_device entropy;
    const auto high = std::uint64_t{entropy()} << 32u;
    const auto token = high | entropy();
    return token == 0 ? 1 : token;
}

} // namespace

Netplay::Netplay(Session& session) : session_(session) {}
Netplay::~Netplay() { stop(); }

std::string Netplay::eligibility(Session& session) {
    if (!session.loaded()) return "LOAD A GAME FIRST.";
    if (session.movieMode() != MovieMode::Inactive) return "STOP THE CURRENT MOVIE FIRST.";
    const auto probe = probeRollback(session);
    log::debug("Rollback state: {} bytes, save {:.3f} ms, load {:.3f} ms", probe.bytes,
               probe.saveMs, probe.loadMs);
    if (!probe.eligible) return "NETPLAY ISN'T AVAILABLE FOR THIS CORE.";
    for (unsigned port = 0; port < 2; ++port) {
        if (session.portDevice(port) != RETRO_DEVICE_JOYPAD)
            return "SELECT JOYPAD FOR BOTH PLAYERS.";
    }
    return {};
}

std::string Netplay::prepare(unsigned delay, bool hosting) {
    if (auto error = eligibility(session_); !error.empty()) return error;
    const auto checksum = session_.contentChecksum();
    if (!checksum) return "COULD NOT CHECKSUM THE GAME.";
    const auto* info = session_.coreInfo();
    Fnv1a64 options;
    for (const auto& option : session_.options().all()) {
        options.update(option.key.c_str(), option.key.size() + 1);
        options.update(option.value.c_str(), option.value.size() + 1);
    }
    for (unsigned port = 0; port < session_.devicePorts(); ++port)
        options.updateValue(session_.portDevice(port));
    const auto fps = session_.avInfo().timing.fps;
    options.updateValue(fps);
    std::vector<std::uint8_t> state;
    if (!session_.serializeState(state, StateUse::Rollback).empty())
        return "COULD NOT SAVE THE STARTING STATE.";
    Fnv1a64 start;
    start.update(state.data(), state.size());
    identity_ = {*checksum, textHash(info->name), textHash(info->version), options.value(),
                 start.value()};
    hosting_ = hosting;
    token_ = socketToken();
    started_ = lastReceive_ = lastSend_ = {};
    rollback_ = std::make_unique<Rollback>(session_, hosting ? 0u : 1u, delay);
    session_.setNetplayActive(true);
    return {};
}

std::string Netplay::host(std::uint16_t port, unsigned delay) {
    if (active()) return "DISCONNECT THE CURRENT SESSION FIRST.";
    if (auto error = socket_.listen(port); !error.empty()) return error;
    if (auto error = prepare(delay, true); !error.empty()) {
        socket_.close();
        return error;
    }
    status_ = "WAITING ON UDP PORT " + std::to_string(socket_.localPort()) + ".";
    return {};
}

std::string Netplay::join(std::string_view address, unsigned delay) {
    if (active()) return "DISCONNECT THE CURRENT SESSION FIRST.";
    auto hostName = address;
    auto port = kPort;
    if (const auto colon = address.find(':'); colon != std::string_view::npos) {
        hostName = address.substr(0, colon);
        const auto suffix = address.substr(colon + 1);
        const auto result = std::from_chars(suffix.data(), suffix.data() + suffix.size(), port);
        if (result.ec != std::errc{} || result.ptr != suffix.data() + suffix.size() || port == 0)
            return "ENTER AN ADDRESS OR ADDRESS:PORT.";
    }
    if (hostName.empty() || hostName.size() > 253) return "ENTER AN ADDRESS OR ADDRESS:PORT.";
    if (auto error = socket_.join(hostName, port); !error.empty()) return error;
    if (auto error = prepare(delay, false); !error.empty()) {
        socket_.close();
        return error;
    }
    status_ = "CONNECTING TO HOST.";
    return {};
}

void Netplay::stop(std::string_view status) {
    if (active() && peerToken_) {
        std::array<std::uint8_t, kHeader> packet{};
        header(packet, kEnd, token_, peerToken_);
        socket_.send(packet);
    }
    socket_.close();
    if (active()) session_.setNetplayActive(false);
    rollback_.reset();
    connected_ = false;
    token_ = peerToken_ = 0;
    status_ = status;
}

void Netplay::receive(std::span<const std::uint8_t> packet, Clock::time_point now) {
    if (packet.size() < kHeader || read<std::uint32_t>(packet, 0) != kMagic) return;
    const auto type = packet[4];
    const auto from = read<std::uint64_t>(packet, 8);
    const auto to = read<std::uint64_t>(packet, 16);
    if (from == 0 || (peerToken_ && from != peerToken_)) return;
    if (type == kReject && !hosting_ && !connected_ && to == token_ &&
        packet.size() == kHeader + 1 && packet[kHeader] < kMismatch.size()) {
        stop(kMismatch[packet[kHeader]]);
    } else if (type == kHello && (to == 0 || to == token_) &&
               packet.size() == kHeader + 5 * sizeof(std::uint64_t)) {
        const std::array values{identity_.game, identity_.core, identity_.version,
                                identity_.options, identity_.start};
        for (std::size_t i = 0; i < values.size(); ++i) {
            if (values[i] == read<std::uint64_t>(packet, kHeader + i * sizeof(std::uint64_t)))
                continue;
            if (hosting_) {
                std::array<std::uint8_t, kHeader + 1> reject{};
                header(reject, kReject, token_, from);
                reject[kHeader] = static_cast<std::uint8_t>(i);
                socket_.send(reject);
                status_ = kMismatch[i];
            } else {
                stop(kMismatch[i]);
            }
            return;
        }
        if (!socket_.pinSender()) {
            stop("COULD NOT CONNECT TO THE PEER.");
            return;
        }
        peerToken_ = from;
        lastReceive_ = now;
    } else if (peerToken_ != 0 && to == token_) {
        if (type == kEnd && packet.size() == kHeader) {
            peerToken_ = 0;
            stop("THE OTHER PLAYER DISCONNECTED.");
            return;
        }
        if (type != kInputs || packet.size() < kHeader + 5) return;
        const auto first = read<std::uint32_t>(packet, kHeader);
        const auto count = packet[kHeader + 4];
        if (count > Rollback::kHistory || packet.size() != kHeader + 5u + 2u * count ||
            first > Rollback::kLastFrame || first + count > Rollback::kLastFrame)
            return;
        for (unsigned i = 0; i < count; ++i) {
            if (!rollback_->receive(first + i,
                                    read<std::uint16_t>(packet, kHeader + 5u + 2u * i))) {
                const auto error = rollback_->error();
                stop(error);
                return;
            }
        }
        connected_ = true;
        lastReceive_ = now;
    }
}

void Netplay::send() {
    {
        std::array<std::uint8_t, kHeader + 5 * sizeof(std::uint64_t)> hello{};
        header(hello, kHello, token_, peerToken_);
        const std::array values{identity_.game, identity_.core, identity_.version,
                                identity_.options, identity_.start};
        for (std::size_t i = 0; i < values.size(); ++i)
            store(hello, kHeader + i * sizeof(std::uint64_t), values[i]);
        socket_.send(hello);
    }
    if (!peerToken_) return;
    std::array<std::uint8_t, kHeader + 5 + 2 * Rollback::kHistory> packet{};
    header(packet, kInputs, token_, peerToken_);
    const auto newest = rollback_->sampled();
    const auto first = newest > Rollback::kHistory ? newest - Rollback::kHistory : 0;
    const auto count = newest - first;
    store(packet, kHeader, first);
    packet[kHeader + 4] = static_cast<std::uint8_t>(count);
    for (std::uint32_t i = 0; i < count; ++i)
        store(packet, kHeader + 5u + 2u * i, rollback_->local(first + i));
    socket_.send(std::span(packet).first(kHeader + 5u + 2u * count));
}

bool Netplay::tick(std::uint16_t buttons, bool runFrame, Clock::time_point now) {
    if (!active()) return false;
    if (started_ == Clock::time_point{}) started_ = now;
    std::array<std::uint8_t, 256> bytes{};
    for (unsigned i = 0; i < 32 && active(); ++i) {
        const auto count = socket_.receive(bytes);
        if (count == 0) break;
        receive(std::span(bytes).first(count), now);
    }
    if (!active()) return false;
    if ((peerToken_ && now - lastReceive_ > 10s) ||
        (!hosting_ && !peerToken_ && now - started_ > 20s)) {
        stop("NETPLAY CONNECTION TIMED OUT.");
        return false;
    }
    if (runFrame && connected_) rollback_->sample(buttons);
    if (now - lastSend_ >= 10ms && (!hosting_ || peerToken_)) {
        send();
        lastSend_ = now;
    }
    if (!connected_) return false;
    const auto advanced = rollback_->advance(runFrame);
    if (!rollback_->error().empty()) {
        const auto error = rollback_->error();
        stop(error);
        return false;
    }
    status_ = !runFrame || advanced ? "CONNECTED." : "WAITING FOR OTHER PLAYER.";
    return advanced;
}

std::uint32_t Netplay::position() const { return rollback_ ? rollback_->position() : 0; }
std::uint32_t Netplay::confirmed() const { return rollback_ ? rollback_->confirmed() : 0; }
std::size_t Netplay::corrections() const { return rollback_ ? rollback_->corrections() : 0; }

} // namespace retroz::emu
