#include "input/InputManager.h"

#include <doctest.h>
#include <libretro.h>

#include <array>

namespace input = retroz::input;

TEST_CASE("default keyboard layout binds the d-pad, face buttons and start/select") {
    const auto b = input::defaultKeyboardBindings();
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_UP] == SDL_SCANCODE_UP);
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_START] == SDL_SCANCODE_RETURN);
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_SELECT] == SDL_SCANCODE_RSHIFT);
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_A] == SDL_SCANCODE_X);
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_B] == SDL_SCANCODE_Z);
    CHECK(b[RETRO_DEVICE_ID_JOYPAD_L3] == SDL_SCANCODE_UNKNOWN);
}

TEST_CASE("keyboardButtons builds a RetroPad bitmask") {
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    const auto bindings = input::defaultKeyboardBindings();
    CHECK(input::keyboardButtons(keys.data(), SDL_SCANCODE_COUNT, bindings) == 0);

    keys[SDL_SCANCODE_X] = true;      // A
    keys[SDL_SCANCODE_RETURN] = true; // Start
    const auto mask = input::keyboardButtons(keys.data(), SDL_SCANCODE_COUNT, bindings);
    CHECK(mask == ((1 << RETRO_DEVICE_ID_JOYPAD_A) | (1 << RETRO_DEVICE_ID_JOYPAD_START)));
}

TEST_CASE("keyboardButtons ignores keys beyond the reported key count") {
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    keys[SDL_SCANCODE_UP] = true;
    CHECK(input::keyboardButtons(keys.data(), 4, input::defaultKeyboardBindings()) == 0);
}

TEST_CASE("gamepad buttons map by position") {
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_SOUTH) == RETRO_DEVICE_ID_JOYPAD_B);
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_EAST) == RETRO_DEVICE_ID_JOYPAD_A);
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_WEST) == RETRO_DEVICE_ID_JOYPAD_Y);
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_NORTH) == RETRO_DEVICE_ID_JOYPAD_X);
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_BACK) ==
          RETRO_DEVICE_ID_JOYPAD_SELECT);
    CHECK(input::retroButtonForGamepadButton(SDL_GAMEPAD_BUTTON_GUIDE) == -1);
}

TEST_CASE("an idle InputManager reports nothing pressed") {
    input::InputManager mgr; // no SDL init needed until poll()
    CHECK(mgr.state(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_MASK) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A) == 0);
    CHECK(mgr.state(9, RETRO_DEVICE_JOYPAD, 0, RETRO_DEVICE_ID_JOYPAD_A) == 0); // bad port
    CHECK(mgr.state(0, RETRO_DEVICE_ANALOG, RETRO_DEVICE_INDEX_ANALOG_LEFT,
                    RETRO_DEVICE_ID_ANALOG_X) == 0);
}

TEST_CASE("suppressed buttons stay hidden until released, then work again") {
    std::uint16_t suppressed = 0b0101; // A and C were held when the GUI closed
    CHECK(input::applySuppression(0b0111, suppressed) == 0b0010); // B is a new press
    CHECK(suppressed == 0b0101);
    CHECK(input::applySuppression(0b0110, suppressed) == 0b0010); // A released, C still held
    CHECK(suppressed == 0b0100);
    CHECK(input::applySuppression(0b0011, suppressed) == 0b0011); // A pressed again: seen
    CHECK(input::applySuppression(0b0000, suppressed) == 0);
    CHECK(suppressed == 0);
}
