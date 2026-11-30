#pragma once

#include "emu/InputSource.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>

namespace retroz::input {

constexpr unsigned kMaxPorts = 4;
constexpr unsigned kJoypadButtons = 16; // RETRO_DEVICE_ID_JOYPAD_B .. R3

// Keyboard binding per RetroPad button, indexed by RETRO_DEVICE_ID_JOYPAD_*.
using KeyboardBindings = std::array<SDL_Scancode, kJoypadButtons>;

// Player 1's default keyboard layout: ZSNES 1.51's (input.psr: Select = RShift, Start = Enter,
// X = S, A = X, L = D, Y = A, B = Z, R = C, arrows for the d-pad).
KeyboardBindings defaultKeyboardBindings();

// Converts pressed keys to a RetroPad bitmask (bit n = RETRO_DEVICE_ID_JOYPAD n).
std::uint16_t keyboardButtons(const bool* keyState, int numKeys, const KeyboardBindings& bindings);

// The RetroPad button an SDL gamepad button maps to, by position (south = B, east = A, ...),
// or -1 if it has none. Triggers are axes and are handled separately.
int retroButtonForGamepadButton(SDL_GamepadButton button);

// Masks buttons in `suppressed` out of `raw` and forgets each one once it is released, so a
// button held across a GUI close doesn't reach the game until it is pressed again.
// Updates `suppressed` and returns the buttons the game should see.
std::uint16_t applySuppression(std::uint16_t raw, std::uint16_t& suppressed);

// The controller state of one port, captured at poll time.
struct PortState {
    std::uint16_t buttons = 0;
    std::array<std::array<std::int16_t, 2>, 2> sticks{}; // [left/right][x/y]
    std::array<std::int16_t, 2> triggers{};              // L2, R2 (0..32767)
};

// Keyboard (on port 0) plus up to four SDL gamepads, one per port in connection order.
class InputManager : public emu::InputSource {
public:
    InputManager();
    ~InputManager() override;
    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    // Handles gamepad hot-plug events. Other events are ignored.
    void handleEvent(const SDL_Event& event);

    // When disabled (e.g. the GUI is open) every port reads as idle.
    void setEnabled(bool enabled) { enabled_ = enabled; }

    // Ignores every button that is held at the next poll until it is released (used when the
    // GUI closes, so the Enter or Esc that closed it never reaches the game).
    void releaseAll() { suppressPending_ = true; }

    void poll() override;
    std::int16_t state(unsigned port, unsigned device, unsigned index, unsigned id) const override;

    const PortState& port(unsigned index) const { return ports_[index]; }

private:
    void addGamepad(SDL_JoystickID id);
    void removeGamepad(SDL_JoystickID id);

    std::array<SDL_Gamepad*, kMaxPorts> gamepads_{};
    std::array<PortState, kMaxPorts> ports_{};
    KeyboardBindings keyboard_;
    std::array<std::uint16_t, kMaxPorts> suppressed_{};
    bool suppressPending_ = false;
    bool enabled_ = true;
};

} // namespace retroz::input
