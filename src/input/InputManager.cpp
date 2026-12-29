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
                                                                     -1,
                                                                     RETRO_DEVICE_ID_JOYPAD_L2,
                                                                     RETRO_DEVICE_ID_JOYPAD_R2,
                                                                     RETRO_DEVICE_ID_JOYPAD_L3,
                                                                     RETRO_DEVICE_ID_JOYPAD_R3,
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
    addButtons(Control::L2, Control::R3);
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

PortState bindingState(const config::PlayerInput& player,
                       const std::function<bool(const Binding&)>& pressed, unsigned turboFrame,
                       bool turbo30hz, bool allowOpposite, bool walking) {
    using config::Control;
    PortState p;
    p.buttons = playerButtons(player, pressed, turboFrame, turbo30hz, allowOpposite);
    if (player.device == 0) return p;
    if (p.buttons & bit(RETRO_DEVICE_ID_JOYPAD_L2)) p.triggers[0] = 0x7FFF;
    if (p.buttons & bit(RETRO_DEVICE_ID_JOYPAD_R2)) p.triggers[1] = 0x7FFF;
    const auto held = [&](Control c) {
        const Binding& b = player[c];
        return !b.empty() && pressed(b);
    };
    p.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT] =
        keyboardStick(held(Control::RightStickUp), held(Control::RightStickDown),
                      held(Control::RightStickLeft), held(Control::RightStickRight), walking);
    return p;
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

void InputManager::configure(const config::Settings::Input& input) {
    if (!input.rumble) stopRumble();
    input_ = input;
}

void InputManager::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) addGamepad(event.gdevice.which);
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED) removeGamepad(event.gdevice.which);
    switch (event.type) {
    case SDL_EVENT_MOUSE_MOTION:
        mousePosition_ = SDL_FPoint{event.motion.x, event.motion.y};
        mouseLive_.dx += event.motion.xrel;
        mouseLive_.dy += event.motion.yrel;
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        mousePosition_ = SDL_FPoint{event.button.x, event.button.y};
        if (event.button.button >= 1 && event.button.button <= 5) {
            const auto mask =
                static_cast<std::uint8_t>(1U << static_cast<unsigned>(event.button.button - 1));
            mouseLive_.buttons = event.button.down
                                     ? (mouseLive_.buttons | mask)
                                     : (mouseLive_.buttons &
                                        static_cast<std::uint8_t>(~static_cast<unsigned>(mask)));
        }
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        mouseLive_.wheelX += static_cast<int>(event.wheel.integer_x);
        mouseLive_.wheelY += static_cast<int>(event.wheel.integer_y);
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        mousePosition_.reset();
        pointerLive_ = {};
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_MINIMIZED: resetMouse(); break;
    default: break;
    }
    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        rememberTap(Binding::key(event.key.scancode));
    } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (const int slot = padSlot(event.gbutton.which); slot >= 0) {
            rememberTap(Binding::button(slot, event.gbutton.button));
        }
    } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               std::abs(static_cast<int>(event.gaxis.value)) > kTriggerThreshold) {
        if (const int slot = padSlot(event.gaxis.which); slot >= 0) {
            rememberTap(Binding::axis(slot, event.gaxis.axis, event.gaxis.value < 0));
        }
    }
}

void InputManager::rememberTap(const Binding& b) {
    const bool gameplayButton = isGameplayButton(b);
    const bool direction = gameplayButton && isDirection(b);
    // A new direction can replace the tail of a released direction on the same device.
    if (direction) {
        std::erase_if(taps_, [&](const Tap& tap) {
            return tap.carried && tap.direction && tap.binding.kind == b.kind &&
                   tap.binding.pad == b.pad;
        });
    }
    // Some games miss a gameplay button visible for only one frame.
    const Tap press{.binding = b, .keepOneMoreDraw = gameplayButton, .direction = direction};
    if (const auto tap = std::ranges::find(taps_, b, &Tap::binding); tap != taps_.end()) {
        *tap = press;
    } else if (taps_.size() < 64) {
        taps_.push_back(press);
    }
}

bool InputManager::isGameplayButton(const Binding& b) const {
    if (b.kind == Binding::Kind::PadAxis) return false;
    if (b.kind == Binding::Kind::PadButton &&
        input_.players[static_cast<std::size_t>(b.pad)].device != 0 &&
        retroButtonForGamepadButton(static_cast<SDL_GamepadButton>(b.code)) >= 0)
        return true;
    return std::ranges::any_of(input_.players, [&](const config::PlayerInput& player) {
        return player.device != 0 && std::ranges::find(player.keys, b) != player.keys.end();
    });
}

bool InputManager::isDirection(const Binding& b) const {
    if (b.kind == Binding::Kind::PadButton) {
        const int button = retroButtonForGamepadButton(static_cast<SDL_GamepadButton>(b.code));
        if (button >= RETRO_DEVICE_ID_JOYPAD_UP && button <= RETRO_DEVICE_ID_JOYPAD_RIGHT)
            return true;
    }
    using config::Control;
    constexpr std::array directions{Control::Up,       Control::Down,     Control::Left,
                                    Control::Right,    Control::UpLeft,   Control::UpRight,
                                    Control::DownLeft, Control::DownRight};
    return std::ranges::any_of(input_.players, [&](const config::PlayerInput& player) {
        return player.device != 0 && std::ranges::any_of(directions, [&](Control direction) {
                   return player[direction] == b;
               });
    });
}

bool InputManager::pressed(const Binding& b, bool thisDrawOnly) const {
    if (held(b)) return true;
    return std::ranges::any_of(
        taps_, [&](const Tap& tap) { return tap.binding == b && (!thisDrawOnly || tap.thisDraw); });
}

bool InputManager::heldOrTapped(const Binding& b) const { return pressed(b, true); }

void InputManager::finishDraw(bool playing) {
    if (!playing) {
        clearTaps();
        stopRumble();
    } else {
        if (polledThisDraw_)
            std::erase_if(taps_, [](const Tap& tap) { return !tap.keepOneMoreDraw; });
        for (auto& tap : taps_) {
            tap.thisDraw = false;
            if (polledThisDraw_) {
                tap.keepOneMoreDraw = false;
                tap.carried = true;
            }
        }
    }
    polledThisDraw_ = false;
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
            rumble_[i] = {};
            std::erase_if(taps_, [i](const Tap& tap) {
                const auto& binding = tap.binding;
                return (binding.kind == Binding::Kind::PadButton ||
                        binding.kind == Binding::Kind::PadAxis) &&
                       binding.pad == static_cast<int>(i);
            });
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
        return b.code >= 0 && b.code < numKeys && keys[b.code];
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
    auto motors = rumble_[port];
    motors[strong ? 1 : 0] = strength;
    // A long duration, renewed with every change; the core sets 0 to stop.
    if (!SDL_RumbleGamepad(pad, motors[1], motors[0], 5000)) return false;
    rumble_[port] = motors;
    return true;
}

void InputManager::stopRumble() {
    for (std::size_t port = 0; port < gamepads_.size(); ++port) {
        auto& motors = rumble_[port];
        if (gamepads_[port] && (motors[0] != 0 || motors[1] != 0)) {
            SDL_RumbleGamepad(gamepads_[port], 0, 0, 0);
            motors = {};
        }
    }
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

void InputManager::resetMouse() {
    mouseLive_ = {};
    mousePosition_.reset();
    pointerLive_ = {};
}

void InputManager::mapPointer(const video::Rect& viewport, float pixelsPerPoint, bool swapButtons) {
    if (!mousePosition_ || pixelsPerPoint <= 0) {
        pointerLive_ = {};
        return;
    }
    const auto primary = swapButtons ? SDL_BUTTON_RMASK : SDL_BUTTON_LMASK;
    pointerLive_ =
        pointerAt(viewport, mousePosition_->x * pixelsPerPoint, mousePosition_->y * pixelsPerPoint,
                  (mouseLive_.buttons & primary) != 0);
}

void InputManager::poll() {
    polledThisDraw_ = true;
    ports_.fill(PortState{});
    pointer_ = enabled_ ? pointerLive_ : Pointer{};
    mouse_ = enabled_ ? mouseLive_ : Mouse{};
    // Movement and wheel turns are since the last poll; the buttons stay held.
    mouseLive_.dx = mouseLive_.dy = 0;
    mouseLive_.wheelX = mouseLive_.wheelY = 0;
    if (!enabled_) return;

    ++turboFrame_;
    const auto pressed = [this](const Binding& b) {
        return !(keyboardToCore_ && b.kind == Binding::Kind::Key) && this->pressed(b, false);
    };
    const bool walking = !input_.walk.empty() && pressed(input_.walk);
    for (std::size_t port = 0; port < kMaxPorts; ++port) {
        // USE PL3/4 AS PL1/2 (pl12s34).
        std::size_t player = port;
        if (input_.swap12and34 && port < 4) player = (port + 2) % 4;
        ports_[port] = bindingState(input_.players[player], pressed, turboFrame_, input_.turbo30hz,
                                    input_.allowOpposite, walking);
    }

    for (std::size_t i = 0; i < gamepads_.size(); ++i) {
        SDL_Gamepad* pad = gamepads_[i];
        if (!pad || input_.players[i].device == 0) continue;
        PortState& p = ports_[i];

        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
            const auto button = static_cast<SDL_GamepadButton>(b);
            const int id = retroButtonForGamepadButton(button);
            if (id >= 0 && this->pressed(Binding::button(static_cast<int>(i), button), false))
                p.buttons |= bit(static_cast<unsigned>(id));
        }

        p.sticks[RETRO_DEVICE_INDEX_ANALOG_LEFT] =
            shapeStick({SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
                        SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)},
                       input_.deadzone, input_.sensitivity);
        // The pad's right stick, unless it's centred and keys are tilting it.
        const auto right = shapeStick({SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
                                       SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)},
                                      input_.deadzone, input_.sensitivity);
        if (right[0] != 0 || right[1] != 0) p.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT] = right;
        // The further pulled of the pad's trigger and a bound key.
        p.triggers = {
            std::max(p.triggers[0], SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)),
            std::max(p.triggers[1], SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER))};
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
                return b.kind == Binding::Kind::Key && pressed(b);
            };
            using config::Control;
            stick = keyboardStick(key(Control::Up), key(Control::Down), key(Control::Left),
                                  key(Control::Right), walking);
        }
    }

    for (std::size_t i = 0; i < ports_.size(); ++i) {
        if (suppressPending_) suppressed_[i] = ports_[i].buttons;
        ports_[i].buttons = applySuppression(ports_[i].buttons, suppressed_[i]);
    }
    suppressPending_ = false;
}

bool InputManager::mousePort(unsigned port) const {
    // The one mouse is player 1's, and any port CONFIG > DEVICES gave a mouse, gun or pointer
    // (a Super Scope in port 2).
    if (port == 0) return true;
    if (port >= kMaxPorts) return false;
    const auto base = static_cast<unsigned>(input_.players[port].coreDevice) & RETRO_DEVICE_MASK;
    return base == RETRO_DEVICE_MOUSE || base == RETRO_DEVICE_LIGHTGUN ||
           base == RETRO_DEVICE_POINTER;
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
        if (!mousePort(port) || index != 0) return 0;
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

    case RETRO_DEVICE_MOUSE: {
        if (!mousePort(port)) return 0;
        const auto held = [&](int sdlButton) -> std::int16_t {
            return (mouse_.buttons & (1U << static_cast<unsigned>(sdlButton - 1))) != 0 ? 1 : 0;
        };
        const auto delta = [](float d) {
            return static_cast<std::int16_t>(std::clamp(std::lround(d), -32767L, 32767L));
        };
        switch (id) {
        case RETRO_DEVICE_ID_MOUSE_X: return delta(mouse_.dx);
        case RETRO_DEVICE_ID_MOUSE_Y: return delta(mouse_.dy);
        case RETRO_DEVICE_ID_MOUSE_LEFT: return held(SDL_BUTTON_LEFT);
        case RETRO_DEVICE_ID_MOUSE_RIGHT: return held(SDL_BUTTON_RIGHT);
        case RETRO_DEVICE_ID_MOUSE_MIDDLE: return held(SDL_BUTTON_MIDDLE);
        case RETRO_DEVICE_ID_MOUSE_BUTTON_4: return held(SDL_BUTTON_X1);
        case RETRO_DEVICE_ID_MOUSE_BUTTON_5: return held(SDL_BUTTON_X2);
        case RETRO_DEVICE_ID_MOUSE_WHEELUP: return mouse_.wheelY > 0 ? 1 : 0;
        case RETRO_DEVICE_ID_MOUSE_WHEELDOWN: return mouse_.wheelY < 0 ? 1 : 0;
        case RETRO_DEVICE_ID_MOUSE_HORIZ_WHEELUP: return mouse_.wheelX > 0 ? 1 : 0;
        case RETRO_DEVICE_ID_MOUSE_HORIZ_WHEELDOWN: return mouse_.wheelX < 0 ? 1 : 0;
        default: return 0;
        }
    }

    case RETRO_DEVICE_LIGHTGUN: {
        // The mouse over the picture, as a light gun aimed at it.
        if (!mousePort(port)) return 0;
        const auto held = [&](int sdlButton) -> std::int16_t {
            return (mouse_.buttons & (1U << static_cast<unsigned>(sdlButton - 1))) != 0 ? 1 : 0;
        };
        switch (id) {
        case RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X: return pointer_.x;
        case RETRO_DEVICE_ID_LIGHTGUN_SCREEN_Y: return pointer_.y;
        case RETRO_DEVICE_ID_LIGHTGUN_IS_OFFSCREEN: return pointer_.inside ? 0 : 1;
        case RETRO_DEVICE_ID_LIGHTGUN_TRIGGER: return held(SDL_BUTTON_LEFT);
        case RETRO_DEVICE_ID_LIGHTGUN_RELOAD: return held(SDL_BUTTON_RIGHT);
        case RETRO_DEVICE_ID_LIGHTGUN_AUX_A: return held(SDL_BUTTON_MIDDLE);
        default: return 0;
        }
    }

    case RETRO_DEVICE_KEYBOARD: {
        if (!enabled_) return 0;
        const SDL_Scancode sc = scancodeForRetroKey(id);
        if (sc == SDL_SCANCODE_UNKNOWN) return 0;
        int count = 0;
        const bool* keys = SDL_GetKeyboardState(&count);
        return keys && static_cast<int>(sc) < count && keys[sc] ? 1 : 0;
    }

    default: return 0;
    }
}

bool InputManager::setSensorState(unsigned port, unsigned action, unsigned /*rate*/) {
    // Only a gamepad's own sensors (sub-device 0): no Nunchuk or other attachment.
    if (port >= kMaxPorts || (action >> RETRO_SENSOR_INDEX_SHIFT) != 0) return false;
    SDL_Gamepad* pad = gamepads_[port];
    if (!pad) return false;
    const unsigned base = RETRO_SENSOR_BASE(action);
    SDL_SensorType type = SDL_SENSOR_INVALID;
    bool enable = false;
    switch (base) {
    case RETRO_SENSOR_ACCELEROMETER_ENABLE: type = SDL_SENSOR_ACCEL, enable = true; break;
    case RETRO_SENSOR_ACCELEROMETER_DISABLE: type = SDL_SENSOR_ACCEL; break;
    case RETRO_SENSOR_GYROSCOPE_ENABLE: type = SDL_SENSOR_GYRO, enable = true; break;
    case RETRO_SENSOR_GYROSCOPE_DISABLE: type = SDL_SENSOR_GYRO; break;
    default: return false;
    }
    if (!SDL_GamepadHasSensor(pad, type)) return false;
    return SDL_SetGamepadSensorEnabled(pad, type, enable);
}

float InputManager::sensorInput(unsigned port, unsigned id) {
    if (port >= kMaxPorts || (id >> RETRO_SENSOR_INDEX_SHIFT) != 0) return 0.0f;
    SDL_Gamepad* pad = gamepads_[port];
    if (!pad) return 0.0f;
    const unsigned base = RETRO_SENSOR_BASE(id);
    const bool accel = base <= RETRO_SENSOR_ACCELEROMETER_Z;
    if (base > RETRO_SENSOR_GYROSCOPE_Z) return 0.0f;
    const SDL_SensorType type = accel ? SDL_SENSOR_ACCEL : SDL_SENSOR_GYRO;
    if (!SDL_GamepadSensorEnabled(pad, type)) return 0.0f;
    std::array<float, 3> v{};
    if (!SDL_GetGamepadSensorData(pad, type, v.data(), 3)) return 0.0f;
    // SDL and libretro use the same axes; SDL's acceleration is in m/s^2, libretro's in g.
    const float value = v[accel ? base : base - RETRO_SENSOR_GYROSCOPE_X];
    return accel ? value / SDL_STANDARD_GRAVITY : value;
}

SDL_Scancode scancodeForRetroKey(unsigned key) {
    if (key >= RETROK_a && key <= RETROK_z) {
        return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (key - RETROK_a));
    }
    if (key >= RETROK_1 && key <= RETROK_9) {
        return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (key - RETROK_1));
    }
    if (key >= RETROK_F1 && key <= RETROK_F12) {
        return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (key - RETROK_F1));
    }
    if (key >= RETROK_F13 && key <= RETROK_F15) {
        return static_cast<SDL_Scancode>(SDL_SCANCODE_F13 + (key - RETROK_F13));
    }
    if (key >= RETROK_KP1 && key <= RETROK_KP9) {
        return static_cast<SDL_Scancode>(SDL_SCANCODE_KP_1 + (key - RETROK_KP1));
    }
    switch (key) {
    case RETROK_0: return SDL_SCANCODE_0;
    case RETROK_KP0: return SDL_SCANCODE_KP_0;
    case RETROK_RETURN: return SDL_SCANCODE_RETURN;
    case RETROK_ESCAPE: return SDL_SCANCODE_ESCAPE;
    case RETROK_BACKSPACE: return SDL_SCANCODE_BACKSPACE;
    case RETROK_TAB: return SDL_SCANCODE_TAB;
    case RETROK_SPACE: return SDL_SCANCODE_SPACE;
    case RETROK_MINUS: return SDL_SCANCODE_MINUS;
    case RETROK_EQUALS: return SDL_SCANCODE_EQUALS;
    case RETROK_LEFTBRACKET: return SDL_SCANCODE_LEFTBRACKET;
    case RETROK_RIGHTBRACKET: return SDL_SCANCODE_RIGHTBRACKET;
    case RETROK_BACKSLASH: return SDL_SCANCODE_BACKSLASH;
    case RETROK_SEMICOLON: return SDL_SCANCODE_SEMICOLON;
    case RETROK_QUOTE: return SDL_SCANCODE_APOSTROPHE;
    case RETROK_BACKQUOTE: return SDL_SCANCODE_GRAVE;
    case RETROK_COMMA: return SDL_SCANCODE_COMMA;
    case RETROK_PERIOD: return SDL_SCANCODE_PERIOD;
    case RETROK_SLASH: return SDL_SCANCODE_SLASH;
    case RETROK_UP: return SDL_SCANCODE_UP;
    case RETROK_DOWN: return SDL_SCANCODE_DOWN;
    case RETROK_LEFT: return SDL_SCANCODE_LEFT;
    case RETROK_RIGHT: return SDL_SCANCODE_RIGHT;
    case RETROK_INSERT: return SDL_SCANCODE_INSERT;
    case RETROK_DELETE: return SDL_SCANCODE_DELETE;
    case RETROK_HOME: return SDL_SCANCODE_HOME;
    case RETROK_END: return SDL_SCANCODE_END;
    case RETROK_PAGEUP: return SDL_SCANCODE_PAGEUP;
    case RETROK_PAGEDOWN: return SDL_SCANCODE_PAGEDOWN;
    case RETROK_LSHIFT: return SDL_SCANCODE_LSHIFT;
    case RETROK_RSHIFT: return SDL_SCANCODE_RSHIFT;
    case RETROK_LCTRL: return SDL_SCANCODE_LCTRL;
    case RETROK_RCTRL: return SDL_SCANCODE_RCTRL;
    case RETROK_LALT: return SDL_SCANCODE_LALT;
    case RETROK_RALT: return SDL_SCANCODE_RALT;
    case RETROK_KP_ENTER: return SDL_SCANCODE_KP_ENTER;
    case RETROK_KP_PERIOD: return SDL_SCANCODE_KP_PERIOD;
    case RETROK_KP_DIVIDE: return SDL_SCANCODE_KP_DIVIDE;
    case RETROK_KP_MULTIPLY: return SDL_SCANCODE_KP_MULTIPLY;
    case RETROK_KP_MINUS: return SDL_SCANCODE_KP_MINUS;
    case RETROK_KP_PLUS: return SDL_SCANCODE_KP_PLUS;
    case RETROK_KP_EQUALS: return SDL_SCANCODE_KP_EQUALS;
    case RETROK_NUMLOCK: return SDL_SCANCODE_NUMLOCKCLEAR;
    case RETROK_CAPSLOCK: return SDL_SCANCODE_CAPSLOCK;
    case RETROK_SCROLLOCK: return SDL_SCANCODE_SCROLLLOCK;
    case RETROK_LSUPER: return SDL_SCANCODE_LGUI;
    case RETROK_RSUPER: return SDL_SCANCODE_RGUI;
    case RETROK_PRINT: return SDL_SCANCODE_PRINTSCREEN;
    case RETROK_BREAK: return SDL_SCANCODE_PAUSE;
    case RETROK_MENU: return SDL_SCANCODE_APPLICATION;
    case RETROK_HELP: return SDL_SCANCODE_HELP;
    case RETROK_UNDO: return SDL_SCANCODE_UNDO;
    case RETROK_OEM_102: return SDL_SCANCODE_NONUSBACKSLASH;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}

unsigned retroKeyForScancode(SDL_Scancode scancode) {
    static const auto keys = [] {
        std::array<unsigned, SDL_SCANCODE_COUNT> table{};
        for (unsigned key = 1; key < RETROK_LAST; ++key) {
            const SDL_Scancode sc = scancodeForRetroKey(key);
            if (sc != SDL_SCANCODE_UNKNOWN) table[static_cast<std::size_t>(sc)] = key;
        }
        return table;
    }();
    const auto index = static_cast<std::size_t>(scancode);
    return index < keys.size() ? keys[index] : static_cast<unsigned>(RETROK_UNKNOWN);
}

std::uint16_t retroModifiers(SDL_Keymod mod) {
    unsigned out = RETROKMOD_NONE;
    if (mod & SDL_KMOD_SHIFT) out |= RETROKMOD_SHIFT;
    if (mod & SDL_KMOD_CTRL) out |= RETROKMOD_CTRL;
    if (mod & SDL_KMOD_ALT) out |= RETROKMOD_ALT;
    if (mod & SDL_KMOD_GUI) out |= RETROKMOD_META;
    if (mod & SDL_KMOD_NUM) out |= RETROKMOD_NUMLOCK;
    if (mod & SDL_KMOD_CAPS) out |= RETROKMOD_CAPSLOCK;
    if (mod & SDL_KMOD_SCROLL) out |= RETROKMOD_SCROLLOCK;
    return static_cast<std::uint16_t>(out);
}

std::uint32_t characterForKey(SDL_Scancode scancode, SDL_Keymod mod) {
    const SDL_Keycode key = SDL_GetKeyFromScancode(scancode, mod, false);
    // Keys that type nothing have codes above Unicode's last.
    return key <= 0x10FFFF ? key : 0;
}

} // namespace retroz::input
