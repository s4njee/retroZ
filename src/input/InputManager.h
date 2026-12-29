#pragma once

#include "config/Settings.h"
#include "emu/InputSource.h"
#include "video/Viewport.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_rect.h>
#include <SDL3/SDL_scancode.h>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace retroz::input {

// A stick reading after the deadzone (radial, rescaled so travel past it starts from zero) and
// sensitivity, both in percent.
std::array<std::int16_t, 2> shapeStick(std::array<std::int16_t, 2> raw, int deadzone,
                                       int sensitivity);
// The left stick from the D-pad keys: full tilt in 8 directions, half with `walk` held.
std::array<std::int16_t, 2> keyboardStick(bool up, bool down, bool left, bool right, bool walk);

// RetroPad button for a binding, including turbo aliases, or -1 for a diagonal.
int retroButtonForControl(config::Control control);

constexpr unsigned kMaxPorts = 5;       // ZSNES's five players (a SNES multitap)
constexpr unsigned kJoypadButtons = 16; // RETRO_DEVICE_ID_JOYPAD_B .. R3

// ReadInputDevice for one player: the RetroPad bitmask (bit n = RETRO_DEVICE_ID_JOYPAD n) its
// bound controls give, with ZSNES's diagonals, its Up+Down / Left+Right filter
// (PlayerDeviceFix) and turbo buttons (pressed while `turboFrame & cb` is 0, where cb is 2 at
// "30 Hz" and 1 otherwise). `pressed` says whether one binding is held.
std::uint16_t playerButtons(const config::PlayerInput& player,
                            const std::function<bool(const Binding&)>& pressed, unsigned turboFrame,
                            bool turbo30hz, bool allowOpposite);

struct PortState {
    std::uint16_t buttons = 0;
    std::array<std::array<std::int16_t, 2>, 2> sticks{}; // [left/right][x/y]
    std::array<std::int16_t, 2> triggers{};              // L2, R2 (0..32767)
};

// What one player's bindings give a port: playerButtons; a bound L2 or R2 as its trigger pulled
// all the way; and the right stick tilted by its four bindings (half way while `walking`).
// Gamepad sticks and triggers are added to this by poll().
PortState bindingState(const config::PlayerInput& player,
                       const std::function<bool(const Binding&)>& pressed, unsigned turboFrame,
                       bool turbo30hz, bool allowOpposite, bool walking);

// The RetroPad button an SDL gamepad button maps to, by position (south = B, east = A, ...),
// or -1 if it has none. Triggers are axes and are handled separately.
int retroButtonForGamepadButton(SDL_GamepadButton button);

// Masks buttons in `suppressed` out of `raw` and forgets each one once it is released, so a
// button held across a GUI close doesn't reach the game until it is pressed again.
// Updates `suppressed` and returns the buttons the game should see.
std::uint16_t applySuppression(std::uint16_t raw, std::uint16_t& suppressed);

// The controller state of one port, captured at poll time.

// libretro's pointer (RETRO_DEVICE_POINTER): where the mouse is over the game image, which a
// core such as melonDS DS treats as a touchscreen.
struct Pointer {
    std::int16_t x = 0, y = 0; // -0x7fff..0x7fff across the image, clamped to its edges
    bool inside = false;       // over the image (not the bars around it)
    bool down = false;         // the primary mouse button is held
};

// The pointer for a mouse at (`px`, `py`), in the same pixels as the game's `viewport`.
Pointer pointerAt(const video::Rect& viewport, float px, float py, bool down);

// libretro's mouse (RETRO_DEVICE_MOUSE): movement since the last poll, the buttons and the
// wheel. Dolphin's Wii Remote binds the buttons to A and B, and the middle one to a shake.
struct Mouse {
    float dx = 0, dy = 0;
    std::uint8_t buttons = 0; // bit (SDL button - 1): left, middle, right, X1, X2
    int wheelX = 0, wheelY = 0;
};

// The SDL scancode for a libretro key (RETROK_*), or SDL_SCANCODE_UNKNOWN, and the other way
// around (RETROK_UNKNOWN).
SDL_Scancode scancodeForRetroKey(unsigned key);
unsigned retroKeyForScancode(SDL_Scancode scancode);
// The held modifiers as RETROKMOD_* flags.
std::uint16_t retroModifiers(SDL_Keymod mod);
// The character (UTF-32) a key types with `mod` held on the user's keyboard layout, or 0.
// Accents typed with a dead key, and input methods, aren't covered.
std::uint32_t characterForKey(SDL_Scancode scancode, SDL_Keymod mod);

// The players' bound keys and gamepad controls, plus SDL gamepads mapped by position onto the
// port matching their connection order (the first pad is player 1's).
class InputManager : public emu::InputSource {
public:
    InputManager();
    ~InputManager() override;
    InputManager(const InputManager&) = delete;
    InputManager& operator=(const InputManager&) = delete;

    // Handles gamepad hot-plug events, and remembers keys and buttons that go down for
    // heldOrTapped().
    void handleEvent(const SDL_Event& event);

    // The INPUT window's settings.
    void configure(const config::Settings::Input& input);

    // Whether a binding is held right now (for the GUI's key prompt and hotkeys).
    bool held(const Binding& binding) const;
    // Held now, or pressed since the last draw. Hotkeys run even when the core skips a frame.
    bool heldOrTapped(const Binding& binding) const;
    // A gameplay tap waits for a core poll if the frontend draws without running a frame.
    // A digital gameplay button tap lasts through two draws that poll the core.
    // Discard pending gameplay input when the menus, picker or background pause take over.
    void finishDraw(bool playing);
    void clearTaps() { taps_.clear(); }
    // The gamepad slot of an SDL joystick id, or -1.
    int padSlot(SDL_JoystickID id) const;

    // When disabled (e.g. the GUI is open) every port reads as idle.
    void setEnabled(bool enabled) { enabled_ = enabled; }
    // GAME FOCUS: keys bound to a player's controls don't press them. Gamepads, and cores that
    // read the keyboard itself, aren't affected.
    void setKeyboardToCore(bool on) { keyboardToCore_ = on; }
    // Maps the last mouse position onto the current game image before the core polls.
    void mapPointer(const video::Rect& viewport, float pixelsPerPoint, bool swapButtons);

    // Ignores every button that is held at the next poll until it is released (used when the
    // GUI closes, so the Enter or Esc that closed it never reaches the game).
    void releaseAll() {
        clearTaps();
        suppressPending_ = true;
        resetMouse();
    }

    void poll() override;
    bool setRumble(unsigned port, bool strong, std::uint16_t strength) override;
    bool setSensorState(unsigned port, unsigned action, unsigned rate) override;
    float sensorInput(unsigned port, unsigned id) override;
    std::int16_t state(unsigned port, unsigned device, unsigned index, unsigned id) const override;

    const PortState& port(unsigned index) const { return ports_[index]; }
    // Whether `port` reads the mouse as a mouse, light gun or pointer.
    bool mousePort(unsigned port) const;

private:
    struct Tap {
        Binding binding;
        bool thisDraw = true;
        bool keepOneMoreDraw = false;
        bool carried = false;
        bool direction = false;
    };

    void addGamepad(SDL_JoystickID id);
    void removeGamepad(SDL_JoystickID id);
    void stopRumble();
    void resetMouse();
    void rememberTap(const Binding& binding);
    bool isGameplayButton(const Binding& binding) const;
    bool isDirection(const Binding& binding) const;
    bool pressed(const Binding& binding, bool thisDrawOnly) const;

    std::array<SDL_Gamepad*, kMaxPorts> gamepads_{};
    std::array<PortState, kMaxPorts> ports_{};
    config::Settings::Input input_;
    unsigned turboFrame_ = 0; // TurboSw
    std::array<std::uint16_t, kMaxPorts> suppressed_{};
    bool suppressPending_ = false;
    std::vector<Tap> taps_;
    bool polledThisDraw_ = false;
    std::array<std::array<std::uint16_t, 2>, kMaxPorts> rumble_{}; // [port][weak/strong]
    bool enabled_ = true;
    bool keyboardToCore_ = false;
    std::optional<SDL_FPoint> mousePosition_; // in SDL window coordinates
    Pointer pointerLive_;                     // mapped for the current draw
    Pointer pointer_;                         // as of the last poll
    Mouse mouseLive_;                         // from mouse events since the last poll
    Mouse mouse_;                             // as of the last poll
};

} // namespace retroz::input
