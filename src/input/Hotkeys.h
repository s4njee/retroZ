// Hotkey edges, as ZSNES's pressed[] array gave them: a hotkey fires once when its binding goes
// down (pressed = 1), then waits for release (pressed = 2).
#pragma once

#include "config/Settings.h"
#include "input/Binding.h"

#include <array>
#include <functional>

namespace retroz::input {

class HotkeyState {
public:
    // Reads every hotkey binding. With `enable` bound, hotkeys on a gamepad count only while
    // `enable` is held (so pad buttons can double as hotkeys); keyboard hotkeys always count.
    void update(const std::array<Binding, config::kHotkeyCount>& bindings, const Binding& enable,
                const std::function<bool(const Binding&)>& held);
    // Went down in the last update.
    bool pressed(config::Hotkey h) const { return pressed_[index(h)]; }
    bool held(config::Hotkey h) const { return held_[index(h)]; }
    // Treats every held hotkey as already handled, so keys held while the GUI was up don't
    // fire when the game resumes.
    void swallowHeld();

private:
    static std::size_t index(config::Hotkey h) { return static_cast<std::size_t>(h); }
    std::array<bool, config::kHotkeyCount> held_{};
    std::array<bool, config::kHotkeyCount> pressed_{};
    std::array<bool, config::kHotkeyCount> swallowed_{};
};

} // namespace retroz::input
