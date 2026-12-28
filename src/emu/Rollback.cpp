#include "emu/Rollback.h"

#include "emu/Session.h"

#include <algorithm>
#include <chrono>

namespace retroz::emu {
namespace {

constexpr std::size_t kStateLimit = 8 * 1024 * 1024;
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

} // namespace

RollbackProbe probeRollback(Session& session) {
    RollbackProbe result;
    if (!session.loaded() || session.hardwareRendered() || session.discCount() > 1 ||
        session.movieMode() != MovieMode::Inactive)
        return result;
    result.bytes = session.stateSize();
    // Benchmark larger states once per sample to report why they are unsuitable for
    // a ring of checkpoints. Keep a separate bound on temporary benchmarking memory.
    if (result.bytes == 0 || result.bytes > 64 * 1024 * 1024) return result;
    constexpr std::size_t count = 24;
    std::array<double, count> saves{}, loads{};
    std::vector<std::uint8_t> state;
    for (std::size_t i = 0; i < count; ++i) {
        auto start = Clock::now();
        if (!session.serializeState(state, StateUse::Rollback).empty()) return result;
        saves[i] = elapsed(start);
        start = Clock::now();
        if (!session.unserializeState(state, false, StateUse::Rollback).empty()) return result;
        loads[i] = elapsed(start);
    }
    std::ranges::sort(saves);
    std::ranges::sort(loads);
    result.saveMs = saves[count - 2];
    result.loadMs = loads[count - 2];
    const auto fps = session.avInfo().timing.fps;
    result.eligible = result.bytes <= kStateLimit && fps > 0 &&
                      (session.serializationQuirks() & RETRO_SERIALIZATION_QUIRK_INCOMPLETE) == 0 &&
                      (result.saveMs + result.loadMs) < 250.0 / fps;
    return result;
}

Rollback::Rollback(Session& session, unsigned slot, unsigned delay)
    : session_(session), slot_(std::min(slot, 1u)), delay_(std::min(delay, kDelay)),
      sampled_(delay_) {}

bool Rollback::receive(std::uint32_t frame, std::uint16_t buttons) {
    const auto oldest = position_ > kWindow ? position_ - kWindow : 0;
    if (frame < oldest || frame > position_ + kWindow + kDelay) return true;
    auto& input = remote(frame);
    if (input.number == frame) {
        if (input.value == buttons) return true;
        error_ = "THE PEER CHANGED A CONFIRMED INPUT.";
        return false;
    }
    input = {frame, buttons};
    if (frame < position_ && states_[frame % states_.size()].remoteValue != buttons)
        dirty_ = std::min(dirty_, frame);
    while (remote(confirmed_).number == confirmed_) ++confirmed_;
    return true;
}

void Rollback::sample(std::uint16_t buttons) {
    if (sampled_ == position_ + delay_) {
        local_[sampled_ % kHistory] = buttons;
        ++sampled_;
    }
}

std::uint16_t Rollback::local(std::uint32_t frame) const {
    return frame < sampled_ && sampled_ - frame <= kHistory ? local_[frame % kHistory] : 0;
}

bool Rollback::save(Checkpoint& point) {
    return session_.stateSize() <= kStateLimit &&
           session_.serializeState(point.state, StateUse::Rollback).empty();
}

void Rollback::run(std::uint32_t frame, bool replay) {
    auto& point = states_[frame % states_.size()];
    if (remote(frame).number == frame) previous_ = remote(frame).value;
    point.remoteValue = previous_;
    std::array<std::uint16_t, 2> pads{};
    pads[slot_] = local(frame);
    pads[1u - slot_] = previous_;
    session_.runNetplayFrame(pads, replay);
}

bool Rollback::advance(bool runFrame) {
    if (!error_.empty()) return false;
    if (dirty_ < position_) {
        auto& point = states_[dirty_ % states_.size()];
        if (!session_.unserializeState(point.state, false, StateUse::Rollback).empty()) {
            error_ = "COULD NOT RESTORE A NETPLAY FRAME.";
            return false;
        }
        const auto start = dirty_;
        previous_ = start == 0 ? 0 : states_[(start - 1) % states_.size()].remoteValue;
        dirty_ = kLastFrame + 1;
        ++corrections_;
        for (auto frame = start; frame < position_; ++frame) {
            if (frame != start && !save(states_[frame % states_.size()])) {
                error_ = "COULD NOT SAVE A NETPLAY FRAME.";
                return false;
            }
            run(frame, true);
        }
    }
    if (!runFrame) return false;
    if (position_ >= kLastFrame) {
        error_ = "NETPLAY FRAME LIMIT REACHED.";
        return false;
    }
    if (position_ >= confirmed_ + kWindow || position_ >= sampled_) return false;
    if (!save(states_[position_ % states_.size()])) {
        error_ = "COULD NOT SAVE A NETPLAY FRAME.";
        return false;
    }
    run(position_++, false);
    return true;
}

} // namespace retroz::emu
