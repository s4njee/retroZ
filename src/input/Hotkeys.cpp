#include "input/Hotkeys.h"

namespace retroz::input {

void HotkeyState::update(const std::array<Binding, config::kHotkeyCount>& bindings,
                         const Binding& enable, const std::function<bool(const Binding&)>& held) {
    const bool padEnabled = enable.empty() || held(enable);
    for (std::size_t i = 0; i < bindings.size(); ++i) {
        const Binding& b = bindings[i];
        const bool countable = !b.empty() && (b.kind == Binding::Kind::Key || padEnabled);
        const bool down = countable && held(b);
        pressed_[i] = down && !held_[i] && !swallowed_[i];
        if (!down) swallowed_[i] = false;
        held_[i] = down;
    }
}

void HotkeyState::swallowHeld() {
    for (std::size_t i = 0; i < held_.size(); ++i) {
        swallowed_[i] = held_[i];
        pressed_[i] = false;
    }
}

} // namespace retroz::input
