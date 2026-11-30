#include "app/Lifecycle.h"

#include "util/Log.h"

namespace retroz {

const char* appStateName(AppState state) {
    switch (state) {
    case AppState::NoGameGUI: return "NoGameGUI";
    case AppState::Running: return "Running";
    case AppState::PausedGUI: return "PausedGUI";
    case AppState::Loading: return "Loading";
    case AppState::Shutdown: return "Shutdown";
    }
    return "?";
}

bool Lifecycle::allowed(AppState from, AppState to) {
    using S = AppState;
    if (to == S::Shutdown) return from != S::Shutdown;
    switch (from) {
    case S::NoGameGUI: return to == S::Loading;
    case S::Loading: return to == S::Running || to == S::NoGameGUI;
    case S::Running: return to == S::PausedGUI || to == S::Loading;
    case S::PausedGUI: return to == S::Running || to == S::Loading;
    case S::Shutdown: return false;
    }
    return false;
}

bool Lifecycle::transition(AppState to, std::string_view reason) {
    if (!allowed(state_, to)) {
        log::warn("Ignoring state change {} -> {} ({})", appStateName(state_), appStateName(to),
                  reason);
        return false;
    }
    log::debug("State {} -> {} ({})", appStateName(state_), appStateName(to), reason);
    state_ = to;
    return true;
}

} // namespace retroz
