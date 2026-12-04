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
    // retro_rumble_interface: `strong` is the low-frequency motor. Returns whether the port has
    // a gamepad that can rumble.
    virtual bool setRumble(unsigned /*port*/, bool /*strong*/, std::uint16_t /*strength*/) {
        return false;
    }
    // retro_sensor_interface: turns a port's accelerometer or gyroscope on or off (`action` is a
    // retro_sensor_action, possibly with a sub-device index), and reads one value (in g, or
    // radians per second). Returns false / 0 where the port has no such sensor.
    virtual bool setSensorState(unsigned /*port*/, unsigned /*action*/, unsigned /*rate*/) {
        return false;
    }
    virtual float sensorInput(unsigned /*port*/, unsigned /*id*/) { return 0.0f; }
};

} // namespace retroz::emu
