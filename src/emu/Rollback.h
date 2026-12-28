#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace retroz::emu {

class Session;

struct RollbackProbe {
    std::size_t bytes = 0;
    double saveMs = 0;
    double loadMs = 0;
    bool eligible = false;
};

// Measures the 95th percentile of each operation with the same save context used in play.
RollbackProbe probeRollback(Session& session);

class Rollback {
public:
    static constexpr unsigned kWindow = 12;
    static constexpr unsigned kDelay = 6;
    static constexpr unsigned kHistory = 32;
    static constexpr std::uint32_t kLastFrame = 0xFFFFFFu;

    Rollback(Session& session, unsigned slot, unsigned delay);
    // Repeated input is harmless. Conflicting values for a retained frame stop the session.
    bool receive(std::uint32_t frame, std::uint16_t buttons);
    void sample(std::uint16_t buttons);
    bool advance(bool runFrame = true);
    std::uint16_t local(std::uint32_t frame) const;
    std::uint32_t sampled() const { return sampled_; }
    std::uint32_t confirmed() const { return confirmed_; }
    std::uint32_t position() const { return position_; }
    std::size_t corrections() const { return corrections_; }
    const std::string& error() const { return error_; }

private:
    struct Input {
        std::uint32_t number = kLastFrame + 1;
        std::uint16_t value = 0;
    };
    struct Checkpoint {
        std::vector<std::uint8_t> state;
        std::uint16_t remoteValue = 0;
    };

    bool save(Checkpoint& point);
    void run(std::uint32_t frame, bool replay);
    Input& remote(std::uint32_t frame) { return remote_[frame % kHistory]; }

    Session& session_;
    unsigned slot_;
    unsigned delay_;
    std::array<Input, kHistory> remote_{};
    std::array<std::uint16_t, kHistory> local_{};
    std::array<Checkpoint, kWindow + 1> states_{};
    std::uint32_t sampled_ = 0;   // exclusive
    std::uint32_t confirmed_ = 0; // first missing remote input
    std::uint32_t position_ = 0;  // next frame to run
    std::uint32_t dirty_ = kLastFrame + 1;
    std::size_t corrections_ = 0;
    std::uint16_t previous_ = 0;
    std::string error_;
};

} // namespace retroz::emu
