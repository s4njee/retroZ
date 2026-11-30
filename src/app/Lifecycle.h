#pragma once

#include <string_view>

namespace retroz {

// What the application is doing. Every change goes through Lifecycle::transition, which
// rejects transitions that make no sense (e.g. resuming a game that isn't loaded).
enum class AppState {
    NoGameGUI, // the GUI over the plain backdrop, nothing loaded
    Running,   // a game is running; the GUI is hidden
    PausedGUI, // the GUI over the frozen game
    Loading,   // a game is being loaded
    Shutdown,  // quitting
};

const char* appStateName(AppState state);

class Lifecycle {
public:
    explicit Lifecycle(AppState initial = AppState::NoGameGUI) : state_(initial) {}

    AppState state() const { return state_; }
    bool guiVisible() const {
        return state_ == AppState::NoGameGUI || state_ == AppState::PausedGUI;
    }

    static bool allowed(AppState from, AppState to);

    // Moves to `to` if allowed and logs it. Returns false (and logs a warning) otherwise.
    bool transition(AppState to, std::string_view reason);

private:
    AppState state_;
};

} // namespace retroz
