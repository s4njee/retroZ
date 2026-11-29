#pragma once

#include <cstdint>

namespace retroz::emu {

// What a running core reads its controllers from. The app uses input::InputManager;
// tests use a scripted fake.
class InputSource {
public:
    virtual ~InputSource() = default;
    virtual void poll() = 0;
    // Same contract as retro_input_state_t.
    virtual std::int16_t state(unsigned port, unsigned device, unsigned index,
                               unsigned id) const = 0;
};

} // namespace retroz::emu
