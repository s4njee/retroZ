#include "input/InputManager.h"

#include "util/Log.h"

#include <SDL3/SDL_keyboard.h>
#include <libretro.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace retroz::input {
namespace {

constexpr std::int16_t kTriggerThreshold = 16384; // half pressed counts as a button press

constexpr std::uint16_t bit(unsigned id) { return static_cast<std::uint16_t>(1u << id); }

} // namespace

int retroButtonForControl(config::Control control) {
    static constexpr std::array<int, config::kControlCount> kButtons{RETRO_DEVICE_ID_JOYPAD_UP,
                                                                     RETRO_DEVICE_ID_JOYPAD_DOWN,
                                                                     RETRO_DEVICE_ID_JOYPAD_LEFT,
                                                                     RETRO_DEVICE_ID_JOYPAD_RIGHT,
                                                                     RETRO_DEVICE_ID_JOYPAD_START,
                                                                     RETRO_DEVICE_ID_JOYPAD_SELECT,
                                                                     RETRO_DEVICE_ID_JOYPAD_A,
                                                                     RETRO_DEVICE_ID_JOYPAD_B,
                                                                     RETRO_DEVICE_ID_JOYPAD_X,
                                                                     RETRO_DEVICE_ID_JOYPAD_Y,
                                                                     RETRO_DEVICE_ID_JOYPAD_L,
                                                                     RETRO_DEVICE_ID_JOYPAD_R,
                                                                     RETRO_DEVICE_ID_JOYPAD_X,
                                                                     RETRO_DEVICE_ID_JOYPAD_Y,
                                                                     RETRO_DEVICE_ID_JOYPAD_L,
                                                                     RETRO_DEVICE_ID_JOYPAD_A,
                                                                     RETRO_DEVICE_ID_JOYPAD_B,
                                                                     RETRO_DEVICE_ID_JOYPAD_R,
                                                                     -1,
                                                                     -1,
                                                                     -1,
                                                                     -1};
    return kButtons[static_cast<std::size_t>(control)];
}

std::uint16_t playerButtons(const config::PlayerInput& player,
                            const std::function<bool(const Binding&)>& pressed, unsigned turboFrame,
                            bool turbo30hz, bool allowOpposite) {
    using config::Control;
    if (player.device == 0) return 0;
    const auto held = [&](Control c) {
        const Binding& b = player[c];
        return !b.empty() && pressed(b);
    };
    constexpr unsigned up = bit(RETRO_DEVICE_ID_JOYPAD_UP);
    constexpr unsigned down = bit(RETRO_DEVICE_ID_JOYPAD_DOWN);
    constexpr unsigned left = bit(RETRO_DEVICE_ID_JOYPAD_LEFT);
    constexpr unsigned right = bit(RETRO_DEVICE_ID_JOYPAD_RIGHT);

    unsigned mask = 0;
    const auto add = [&](Control c, unsigned bits) {
        if (held(c)) mask |= bits;
    };
    const auto addButtons = [&](Control first, Control last) {
        for (auto i = static_cast<unsigned>(first); i <= static_cast<unsigned>(last); ++i) {
            const auto control = static_cast<Control>(i);
            add(control, bit(static_cast<unsigned>(retroButtonForControl(control))));
        }
    };
    addButtons(Control::Up, Control::R);
    add(Control::UpLeft, up | left);
    add(Control::UpRight, up | right);
    add(Control::DownLeft, down | left);
    add(Control::DownRight, down | right);

    if (!allowOpposite) {
        if ((mask & (up | down)) == (up | down)) mask &= ~(up | down);
        if ((mask & (left | right)) == (left | right)) mask &= ~(left | right);
    }

    const unsigned cb = turbo30hz ? 2u : 1u;
    if ((turboFrame & cb) == 0) {
        addButtons(Control::TurboX, Control::TurboR);
    }
    return static_cast<std::uint16_t>(mask);
}

int retroButtonForGamepadButton(SDL_GamepadButton button) {
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return RETRO_DEVICE_ID_JOYPAD_B;
    case SDL_GAMEPAD_BUTTON_EAST: return RETRO_DEVICE_ID_JOYPAD_A;
    case SDL_GAMEPAD_BUTTON_WEST: return RETRO_DEVICE_ID_JOYPAD_Y;
    case SDL_GAMEPAD_BUTTON_NORTH: return RETRO_DEVICE_ID_JOYPAD_X;
    case SDL_GAMEPAD_BUTTON_BACK: return RETRO_DEVICE_ID_JOYPAD_SELECT;
    case SDL_GAMEPAD_BUTTON_START: return RETRO_DEVICE_ID_JOYPAD_START;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return RETRO_DEVICE_ID_JOYPAD_L3;
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return RETRO_DEVICE_ID_JOYPAD_R3;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return RETRO_DEVICE_ID_JOYPAD_L;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return RETRO_DEVICE_ID_JOYPAD_R;
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return RETRO_DEVICE_ID_JOYPAD_UP;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return RETRO_DEVICE_ID_JOYPAD_DOWN;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return RETRO_DEVICE_ID_JOYPAD_LEFT;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return RETRO_DEVICE_ID_JOYPAD_RIGHT;
    default: return -1;
    }
}

InputManager::InputManager() = default;

InputManager::~InputManager() {
    for (SDL_Gamepad*& pad : gamepads_) {
        if (pad) SDL_CloseGamepad(pad);
        pad = nullptr;
    }
}

void InputManager::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) addGamepad(event.gdevice.which);
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED) removeGamepad(event.gdevice.which);
    if (taps_.size() >= 64) return; // nobody is clearing them (no game running)
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        taps_.push_back(Binding::key(event.key.scancode));
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (const int slot = padSlot(event.gbutton.which); slot >= 0) {
            taps_.push_back(Binding::button(slot, event.gbutton.button));
        }
    } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               std::abs(static_cast<int>(event.gaxis.value)) > kTriggerThreshold) {
        if (const int slot = padSlot(event.gaxis.which); slot >= 0) {
            taps_.push_back(Binding::axis(slot, event.gaxis.axis, event.gaxis.value < 0));
        }
    }
}

bool InputManager::heldOrTapped(const Binding& b) const {
    if (held(b)) return true;
    return std::ranges::any_of(taps_, [&](const Binding& t) {
        return t.kind == b.kind && t.code == b.code && t.pad == b.pad && t.negative == b.negative;
    });
}

void InputManager::addGamepad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : gamepads_) {
        if (pad && SDL_GetGamepadID(pad) == id) return; // already open
    }
    const auto slot = std::ranges::find(gamepads_, nullptr);
    if (slot == gamepads_.end()) {
        log::info("Ignoring gamepad {}: all {} ports are in use", id, kMaxPorts);
        return;
    }
    *slot = SDL_OpenGamepad(id);
    if (!*slot) {
        log::warn("Could not open gamepad {}: {}", id, SDL_GetError());
        return;
    }
    const char* name = SDL_GetGamepadName(*slot);
    log::info("Gamepad connected on port {}: {}", slot - gamepads_.begin() + 1,
              name ? name : "unknown");
}

void InputManager::removeGamepad(SDL_JoystickID id) {
    for (std::size_t i = 0; i < gamepads_.size(); ++i) {
        if (gamepads_[i] && SDL_GetGamepadID(gamepads_[i]) == id) {
            SDL_CloseGamepad(gamepads_[i]);
            gamepads_[i] = nullptr;
            ports_[i] = PortState{};
            log::info("Gamepad disconnected from port {}", i + 1);
        }
    }
}

std::uint16_t applySuppression(std::uint16_t raw, std::uint16_t& suppressed) {
    const unsigned held = raw;
    suppressed = static_cast<std::uint16_t>(held & suppressed);
    return static_cast<std::uint16_t>(held & ~static_cast<unsigned>(suppressed));
}

int InputManager::padSlot(SDL_JoystickID id) const {
    for (std::size_t i = 0; i < gamepads_.size(); ++i) {
        if (gamepads_[i] && SDL_GetGamepadID(gamepads_[i]) == id) return static_cast<int>(i);
    }
    return -1;
}

bool InputManager::held(const Binding& b) const {
    switch (b.kind) {
    case Binding::Kind::None: return false;
    case Binding::Kind::Key: {
        int numKeys = 0;
        const bool* keys = SDL_GetKeyboardState(&numKeys); // SDL's own array; cheap
        return b.code < numKeys && keys[b.code];
    }
    case Binding::Kind::PadButton:
    case Binding::Kind::PadAxis: {
        if (b.pad < 0 || b.pad >= static_cast<int>(gamepads_.size())) return false;
        SDL_Gamepad* pad = gamepads_[static_cast<std::size_t>(b.pad)];
        if (!pad) return false;
        if (b.kind == Binding::Kind::PadButton) {
            return SDL_GetGamepadButton(pad, static_cast<SDL_GamepadButton>(b.code));
        }
        const int v = SDL_GetGamepadAxis(pad, static_cast<SDL_GamepadAxis>(b.code));
        return b.negative ? v < -kTriggerThreshold : v > kTriggerThreshold;
    }
    }
    return false;
}

std::array<std::int16_t, 2> shapeStick(std::array<std::int16_t, 2> raw, int deadzone,
                                       int sensitivity) {
    const double x = raw[0] / 32767.0;
    const double y = raw[1] / 32767.0;
    const double length = std::sqrt(x * x + y * y);
    const double dead = std::clamp(deadzone, 0, 90) / 100.0;
    if (length <= dead || length == 0.0) return {0, 0};
    const double scaled =
        std::min(1.0, (length - dead) / (1.0 - dead) * std::clamp(sensitivity, 50, 200) / 100.0);
    const auto axis = [&](double v) {
        return static_cast<std::int16_t>(
            std::lround(std::clamp(v / length * scaled, -1.0, 1.0) * 32767.0));
    };
    return {axis(x), axis(y)};
}

std::array<std::int16_t, 2> keyboardStick(bool up, bool down, bool left, bool right, bool walk) {
    const int dx = (right ? 1 : 0) - (left ? 1 : 0);
    const int dy = (down ? 1 : 0) - (up ? 1 : 0);
    if (dx == 0 && dy == 0) return {0, 0};
    const double tilt = (walk ? 0.5 : 1.0) * (dx != 0 && dy != 0 ? 0.70710678 : 1.0) * 32767.0;
    return {static_cast<std::int16_t>(std::lround(dx * tilt)),
            static_cast<std::int16_t>(std::lround(dy * tilt))};
}

bool InputManager::setRumble(unsigned port, bool strong, std::uint16_t strength) {
    if (port >= kMaxPorts || !input_.rumble) return false;
    SDL_Gamepad* pad = gamepads_[port];
    if (!pad) return false;
    rumble_[port][strong ? 1 : 0] = strength;
    // A long duration, renewed with every change; the core sets 0 to stop.
    return SDL_RumbleGamepad(pad, rumble_[port][1], rumble_[port][0], 5000);
}

Pointer pointerAt(const video::Rect& viewport, float px, float py, bool down) {
    Pointer p;
    if (viewport.width <= 0 || viewport.height <= 0) return p;
    // The image's left and top edges are -0x7fff, its right and bottom edges 0x7fff.
    const auto axis = [](float at, int origin, int size) {
        const float t = (at - static_cast<float>(origin)) / static_cast<float>(size);
        return std::clamp(t, 0.0f, 1.0f);
    };
    const float tx = axis(px, viewport.x, viewport.width);
    const float ty = axis(py, viewport.y, viewport.height);
    p.x = static_cast<std::int16_t>(std::lround(tx * 0xFFFE) - 0x7FFF);
    p.y = static_cast<std::int16_t>(std::lround(ty * 0xFFFE) - 0x7FFF);
    p.inside = px >= static_cast<float>(viewport.x) &&
               px < static_cast<float>(viewport.x + viewport.width) &&
               py >= static_cast<float>(viewport.y) &&
               py < static_cast<float>(viewport.y + viewport.height);
    p.down = down;
    return p;
}

void InputManager::poll() {
    ports_.fill(PortState{});
    pointer_ = enabled_ ? pointerLive_ : Pointer{};
    if (!enabled_) return;

    ++turboFrame_;
    const auto pressed = [this](const Binding& b) { return held(b); };
    for (std::size_t port = 0; port < kMaxPorts; ++port) {
        // USE PL3/4 AS PL1/2 (pl12s34).
        std::size_t player = port;
        if (input_.swap12and34 && port < 4) player = (port + 2) % 4;
        ports_[port].buttons = playerButtons(input_.players[player], pressed, turboFrame_,
                                             input_.turbo30hz, input_.allowOpposite);
    }

    for (std::size_t i = 0; i < gamepads_.size(); ++i) {
        SDL_Gamepad* pad = gamepads_[i];
        if (!pad || input_.players[i].device == 0) continue;
        PortState& p = ports_[i];

        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
            const auto button = static_cast<SDL_GamepadButton>(b);
            const int id = retroButtonForGamepadButton(button);
            if (id >= 0 && SDL_GetGamepadButton(pad, button))
                p.buttons |= bit(static_cast<unsigned>(id));
        }

        p.sticks[RETRO_DEVICE_INDEX_ANALOG_LEFT] =
            shapeStick({SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
                        SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)},
                       input_.deadzone, input_.sensitivity);
        p.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT] =
            shapeStick({SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
                        SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)},
                       input_.deadzone, input_.sensitivity);
        p.triggers = {SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
                      SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)};
        if (p.triggers[0] > kTriggerThreshold) p.buttons |= bit(RETRO_DEVICE_ID_JOYPAD_L2);
        if (p.triggers[1] > kTriggerThreshold) p.buttons |= bit(RETRO_DEVICE_ID_JOYPAD_R2);
    }

    // The keyboard's D-pad keys tilt the left stick too, when no gamepad stick is moving it.
    if (input_.keyboardStick) {
        for (std::size_t port = 0; port < kMaxPorts; ++port) {
            auto& stick = ports_[port].sticks[RETRO_DEVICE_INDEX_ANALOG_LEFT];
            const auto& player = input_.players[port];
            if (player.device == 0 || stick[0] != 0 || stick[1] != 0) continue;
            const auto key = [&](config::Control c) {
                const Binding& b = player[c];
                return b.kind == Binding::Kind::Key && held(b);
            };
            using config::Control;
            stick = keyboardStick(key(Control::Up), key(Control::Down), key(Control::Left),
                                  key(Control::Right), !input_.walk.empty() && held(input_.walk));
        }
    }

    for (std::size_t i = 0; i < ports_.size(); ++i) {
        if (suppressPending_) suppressed_[i] = ports_[i].buttons;
        ports_[i].buttons = applySuppression(ports_[i].buttons, suppressed_[i]);
    }
    suppressPending_ = false;
}

std::int16_t InputManager::state(unsigned port, unsigned device, unsigned index,
                                 unsigned id) const {
    if (port >= kMaxPorts) return 0;
    const PortState& p = ports_[port];

    switch (device & RETRO_DEVICE_MASK) {
    case RETRO_DEVICE_JOYPAD:
        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(p.buttons);
        return id < kJoypadButtons && (p.buttons & bit(id)) ? 1 : 0;

    case RETRO_DEVICE_ANALOG:
        if (index == RETRO_DEVICE_INDEX_ANALOG_LEFT || index == RETRO_DEVICE_INDEX_ANALOG_RIGHT) {
            return id <= RETRO_DEVICE_ID_ANALOG_Y ? p.sticks[index][id] : 0;
        }
        if (index == RETRO_DEVICE_INDEX_ANALOG_BUTTON) {
            if (id == RETRO_DEVICE_ID_JOYPAD_L2) return p.triggers[0];
            if (id == RETRO_DEVICE_ID_JOYPAD_R2) return p.triggers[1];
            return id < kJoypadButtons && (p.buttons & bit(id)) ? 0x7FFF : 0;
        }
        return 0;

    case RETRO_DEVICE_POINTER: {
        // One mouse, as the first touch; libretro asks it through port 0.
        if (port != 0 || index != 0) return 0;
        const bool pressed = pointer_.down && pointer_.inside;
        switch (id) {
        case RETRO_DEVICE_ID_POINTER_X: return pointer_.x;
        case RETRO_DEVICE_ID_POINTER_Y: return pointer_.y;
        case RETRO_DEVICE_ID_POINTER_PRESSED:
        case RETRO_DEVICE_ID_POINTER_COUNT: return pressed ? 1 : 0; // one touch, or none
        case RETRO_DEVICE_ID_POINTER_IS_OFFSCREEN: return pointer_.inside ? 0 : 1;
        default: return 0;
        }
    }

    default: return 0;
    }
}

} // namespace retroz::input
