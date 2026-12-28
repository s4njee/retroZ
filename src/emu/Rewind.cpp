#include "emu/Rewind.h"

#include "emu/Session.h"
#include "util/Log.h"

#include <algorithm>

namespace retroz::emu {

void Rewind::configure(int states, int intervalFrames) {
    const auto count = static_cast<std::size_t>(std::clamp(states, 0, 99));
    interval_ = std::max(intervalFrames, 1);
    if (ring_.size() != count) {
        ring_.assign(count, {});
    }
    clear();
}

void Rewind::clear() {
    for (auto& state : ring_) state.clear();
    latest_ = 0;
    earliest_ = 0;
    passed_ = false;
    timer_ = 1;
    doubleTimer_ = 1;
}

void Rewind::newGame() {
    clear();
    tooBig_ = false;
}

int Rewind::stored() const {
    return static_cast<int>(std::ranges::count_if(ring_, [](const auto& s) { return !s.empty(); }));
}

void Rewind::frame(Session& session) {
    if (!enabled() || tooBig_) return;
    --doubleTimer_;
    if (--timer_ <= 0) backup(session);
}

void Rewind::backup(Session& session) {
    const int n = static_cast<int>(ring_.size());
    auto& slot = ring_[static_cast<std::size_t>(latest_)];
    if (auto err = session.serializeState(slot, StateUse::Rewind); !err.empty()) {
        slot.clear();
        timer_ = interval_;
        return;
    }
    if (slot.size() > limit_) {
        log::info("Rewind is off for this game: its states are {} MB",
                  slot.size() / (std::size_t{1} << 20U));
        tooBig_ = true;
        clear();
        return;
    }
    if (passed_) {
        earliest_ = (earliest_ + 1) % n;
        passed_ = false;
    }
    latest_ = (latest_ + 1) % n;
    if (latest_ == earliest_) passed_ = true;
    timer_ = interval_;
    if (doubleTimer_ <= 0) doubleTimer_ += interval_;
}

bool Rewind::rewind(Session& session) {
    if (!enabled() || tooBig_) return false;
    const int n = static_cast<int>(ring_.size());
    int pos = latest_;
    if (pos != (earliest_ + 1) % n) {
        if (doubleTimer_ > interval_) {
            // Rewound again within one interval: skip the state just restored.
            pos = (pos == 1 || n == 1) ? n - 1 : (pos != 0 ? pos - 2 : n - 2);
        } else {
            pos = pos != 0 ? pos - 1 : n - 1;
        }
    } else {
        pos = earliest_;
    }
    const auto& state = ring_[static_cast<std::size_t>(pos)];
    if (state.empty()) return false; // ZSNES would read an unused buffer here
    if (auto err = session.unserializeState(state, false, StateUse::Rewind); !err.empty()) {
        log::warn("Rewind failed: {}", err);
        return false;
    }
    latest_ = (pos + 1) % n;
    timer_ = interval_;
    doubleTimer_ = 2 * interval_;
    return true;
}

} // namespace retroz::emu
