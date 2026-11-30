#include "input/InputManager.h"

#include "util/Log.h"

#include <SDL3/SDL_keyboard.h>
#include <libretro.h>

#include <algorithm>

namespace retroz::input {
namespace {

constexpr std::int16_t kTriggerThreshold = 16384; // half pressed counts as a button press

std::uint16_t bit(unsigned id) { return static_cast<std::uint16_t>(1u << id); }

} // namespace

KeyboardBindings defaultKeyboardBindings() {
    KeyboardBindings b{};
    b.fill(SDL_SCANCODE_UNKNOWN);
    b[RETRO_DEVICE_ID_JOYPAD_UP] = SDL_SCANCODE_UP;
    b[RETRO_DEVICE_ID_JOYPAD_DOWN] = SDL_SCANCODE_DOWN;
    b[RETRO_DEVICE_ID_JOYPAD_LEFT] = SDL_SCANCODE_LEFT;
    b[RETRO_DEVICE_ID_JOYPAD_RIGHT] = SDL_SCANCODE_RIGHT;
    b[RETRO_DEVICE_ID_JOYPAD_START] = SDL_SCANCODE_RETURN;
    b[RETRO_DEVICE_ID_JOYPAD_SELECT] = SDL_SCANCODE_RSHIFT;
    b[RETRO_DEVICE_ID_JOYPAD_A] = SDL_SCANCODE_X;
    b[RETRO_DEVICE_ID_JOYPAD_B] = SDL_SCANCODE_Z;
    b[RETRO_DEVICE_ID_JOYPAD_X] = SDL_SCANCODE_S;
    b[RETRO_DEVICE_ID_JOYPAD_Y] = SDL_SCANCODE_A;
    b[RETRO_DEVICE_ID_JOYPAD_L] = SDL_SCANCODE_D;
    b[RETRO_DEVICE_ID_JOYPAD_R] = SDL_SCANCODE_C;
    return b;
}

std::uint16_t keyboardButtons(const bool* keyState, int numKeys, const KeyboardBindings& bindings) {
    std::uint16_t mask = 0;
    for (unsigned id = 0; id < kJoypadButtons; ++id) {
        const SDL_Scancode key = bindings[id];
        if (key != SDL_SCANCODE_UNKNOWN && key < numKeys && keyState[key]) mask |= bit(id);
    }
    return mask;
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

InputManager::InputManager() : keyboard_(defaultKeyboardBindings()) {}

InputManager::~InputManager() {
    for (SDL_Gamepad*& pad : gamepads_) {
        if (pad) SDL_CloseGamepad(pad);
        pad = nullptr;
    }
}

void InputManager::handleEvent(const SDL_Event& event) {
    if (event.type == SDL_EVENT_GAMEPAD_ADDED) addGamepad(event.gdevice.which);
    if (event.type == SDL_EVENT_GAMEPAD_REMOVED) removeGamepad(event.gdevice.which);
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

void InputManager::poll() {
    ports_.fill(PortState{});
    if (!enabled_) return;

    int numKeys = 0;
    const bool* keys = SDL_GetKeyboardState(&numKeys);
    ports_[0].buttons = keyboardButtons(keys, numKeys, keyboard_);

    for (std::size_t i = 0; i < gamepads_.size(); ++i) {
        SDL_Gamepad* pad = gamepads_[i];
        if (!pad) continue;
        PortState& p = ports_[i];

        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; ++b) {
            const auto button = static_cast<SDL_GamepadButton>(b);
            const int id = retroButtonForGamepadButton(button);
            if (id >= 0 && SDL_GetGamepadButton(pad, button))
                p.buttons |= bit(static_cast<unsigned>(id));
        }

        p.sticks[RETRO_DEVICE_INDEX_ANALOG_LEFT] = {
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX),
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)};
        p.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT] = {
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX),
            SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY)};
        p.triggers = {SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER),
                      SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)};
        if (p.triggers[0] > kTriggerThreshold) p.buttons |= bit(RETRO_DEVICE_ID_JOYPAD_L2);
        if (p.triggers[1] > kTriggerThreshold) p.buttons |= bit(RETRO_DEVICE_ID_JOYPAD_R2);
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

    default: return 0;
    }
}

} // namespace retroz::input
