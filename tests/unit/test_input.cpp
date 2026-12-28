#include "input/InputManager.h"

#include <doctest.h>
#include <libretro.h>

#include <array>
#include <initializer_list>
#include <string>
#include <vector>

namespace input = retroz::input;

using retroz::config::Control;
using retroz::input::Binding;

namespace {

// Presses whatever keys are in `held`.
auto keysHeld(std::initializer_list<SDL_Scancode> list) {
    // Copied: an initializer_list's array doesn't outlive the full expression.
    return [held = std::vector<SDL_Scancode>(list)](const Binding& b) {
        if (b.kind != Binding::Kind::Key) return false;
        for (SDL_Scancode k : held) {
            if (b.code == k) return true;
        }
        return false;
    };
}

constexpr std::uint16_t bit(unsigned id) { return static_cast<std::uint16_t>(1u << id); }

} // namespace

TEST_CASE("player 1's default keys are ZSNES 1.51's") {
    const auto players = retroz::config::defaultPlayers();
    const auto& p1 = players[0];
    CHECK(p1[Control::Up] == Binding::key(SDL_SCANCODE_UP));
    CHECK(p1[Control::Start] == Binding::key(SDL_SCANCODE_RETURN));
    CHECK(p1[Control::Select] == Binding::key(SDL_SCANCODE_RSHIFT));
    CHECK(p1[Control::A] == Binding::key(SDL_SCANCODE_X));
    CHECK(p1[Control::B] == Binding::key(SDL_SCANCODE_Z));
    CHECK(p1[Control::X] == Binding::key(SDL_SCANCODE_S));
    CHECK(p1[Control::Y] == Binding::key(SDL_SCANCODE_A));
    CHECK(p1[Control::L] == Binding::key(SDL_SCANCODE_D));
    CHECK(p1[Control::R] == Binding::key(SDL_SCANCODE_C));
    CHECK(p1[Control::TurboA].empty());
    for (std::size_t i = 1; i < players.size(); ++i) {
        for (const auto& b : players[i].keys) CHECK(b.empty());
    }
}

TEST_CASE("playerButtons builds a RetroPad bitmask from the bindings") {
    const auto p1 = retroz::config::defaultPlayers()[0];
    CHECK(input::playerButtons(p1, keysHeld({}), 0, true, false) == 0);
    const auto mask =
        input::playerButtons(p1, keysHeld({SDL_SCANCODE_X, SDL_SCANCODE_RETURN}), 0, true, false);
    CHECK(mask == (bit(RETRO_DEVICE_ID_JOYPAD_A) | bit(RETRO_DEVICE_ID_JOYPAD_START)));

    auto none = p1;
    none.device = 0; // NONE: the player reads as idle
    CHECK(input::playerButtons(none, keysHeld({SDL_SCANCODE_X}), 0, true, false) == 0);
}

TEST_CASE("opposite directions cancel unless ALLOW U+D/L+R is on (PlayerDeviceFix)") {
    const auto p1 = retroz::config::defaultPlayers()[0];
    const auto both = keysHeld({SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT});
    CHECK(input::playerButtons(p1, both, 0, true, false) == bit(RETRO_DEVICE_ID_JOYPAD_LEFT));
    CHECK(input::playerButtons(p1, both, 0, true, true) ==
          (bit(RETRO_DEVICE_ID_JOYPAD_UP) | bit(RETRO_DEVICE_ID_JOYPAD_DOWN) |
           bit(RETRO_DEVICE_ID_JOYPAD_LEFT)));
}

TEST_CASE("diagonal keys press two directions") {
    auto p1 = retroz::config::defaultPlayers()[0];
    p1[Control::UpRight] = Binding::key(SDL_SCANCODE_KP_9);
    CHECK(input::playerButtons(p1, keysHeld({SDL_SCANCODE_KP_9}), 0, true, false) ==
          (bit(RETRO_DEVICE_ID_JOYPAD_UP) | bit(RETRO_DEVICE_ID_JOYPAD_RIGHT)));
}

TEST_CASE("turbo buttons pulse: 2 frames on, 2 off at 30 Hz; every other frame otherwise") {
    auto p1 = retroz::config::defaultPlayers()[0];
    p1[Control::TurboA] = Binding::key(SDL_SCANCODE_KP_1);
    const auto held = keysHeld({SDL_SCANCODE_KP_1});
    const auto a = bit(RETRO_DEVICE_ID_JOYPAD_A);
    std::string at30, at60;
    for (unsigned frame = 0; frame < 8; ++frame) {
        at30 += input::playerButtons(p1, held, frame, true, false) == a ? '1' : '0';
        at60 += input::playerButtons(p1, held, frame, false, false) == a ? '1' : '0';
    }
    CHECK(at30 == "11001100");
    CHECK(at60 == "10101010");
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

TEST_CASE("the mouse over the game is libretro's pointer, clamped and offscreen outside it") {
    // A 512x768 game image at (100, 0) in a 712x768 window.
    const retroz::video::Rect game{100, 0, 512, 768};
    auto p = input::pointerAt(game, 100.0f, 0.0f, true);
    CHECK(p.x == -0x7FFF);
    CHECK(p.y == -0x7FFF);
    CHECK(p.inside);
    p = input::pointerAt(game, 356.0f, 576.0f, true); // the middle of the bottom screen
    CHECK(p.x == 0);
    CHECK(p.y == 0x4000); // three quarters down
    p = input::pointerAt(game, 612.0f, 768.0f, false);
    CHECK(p.x == 0x7FFF);
    CHECK(p.y == 0x7FFF);
    CHECK_FALSE(p.inside);                           // just past the last pixel
    p = input::pointerAt(game, 20.0f, 300.0f, true); // the bar on the left
    CHECK(p.x == -0x7FFF);
    CHECK_FALSE(p.inside);
    CHECK_FALSE(input::pointerAt({}, 1.0f, 1.0f, true).inside);

    input::InputManager mgr;
    mgr.setPointer(input::pointerAt(game, 356.0f, 576.0f, true));
    // Nothing reaches the core before the next poll.
    CHECK(mgr.state(0, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_PRESSED) == 0);
}

TEST_CASE("the mouse is libretro's mouse and light gun, as of each poll") {
    input::InputManager mgr;
    mgr.setPointer({.x = 1000, .y = -2000, .inside = true, .down = false});
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.xrel = 12.0f;
    e.motion.yrel = -3.0f;
    mgr.handleEvent(e);
    mgr.handleEvent(e);
    e = {};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_MIDDLE;
    e.button.down = true;
    mgr.handleEvent(e);
    e = {};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.integer_y = -1;
    mgr.handleEvent(e);
    // Nothing reaches the core before the next poll.
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X) == 0);

    mgr.poll();
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X) == 24);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_Y) == -6);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_MIDDLE) == 1);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_LEFT) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_WHEELDOWN) == 1);
    CHECK(mgr.state(1, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X) == 0); // one mouse
    CHECK(mgr.state(0, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X) == 1000);
    CHECK(mgr.state(0, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_Y) == -2000);
    CHECK(mgr.state(0, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_IS_OFFSCREEN) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_AUX_A) == 1);

    // Movement and the wheel are per poll; buttons stay held until released.
    mgr.poll();
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_X) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_WHEELDOWN) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_MIDDLE) == 1);
    // Closing the GUI forgets everything the mouse did while it was open.
    mgr.releaseAll();
    mgr.poll();
    CHECK(mgr.state(0, RETRO_DEVICE_MOUSE, 0, RETRO_DEVICE_ID_MOUSE_MIDDLE) == 0);
}

TEST_CASE("libretro keys map to SDL scancodes") {
    CHECK(input::scancodeForRetroKey(RETROK_a) == SDL_SCANCODE_A);
    CHECK(input::scancodeForRetroKey(RETROK_z) == SDL_SCANCODE_Z);
    CHECK(input::scancodeForRetroKey(RETROK_0) == SDL_SCANCODE_0);
    CHECK(input::scancodeForRetroKey(RETROK_9) == SDL_SCANCODE_9);
    CHECK(input::scancodeForRetroKey(RETROK_F12) == SDL_SCANCODE_F12);
    CHECK(input::scancodeForRetroKey(RETROK_KP5) == SDL_SCANCODE_KP_5);
    CHECK(input::scancodeForRetroKey(RETROK_LEFT) == SDL_SCANCODE_LEFT);
    CHECK(input::scancodeForRetroKey(RETROK_RETURN) == SDL_SCANCODE_RETURN);
    CHECK(input::scancodeForRetroKey(RETROK_UNKNOWN) == SDL_SCANCODE_UNKNOWN);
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

TEST_CASE("a key tapped between two frames still counts for hotkeys until the taps clear") {
    retroz::input::InputManager input;
    const auto f2 = retroz::input::Binding::key(SDL_SCANCODE_F2);
    CHECK_FALSE(input.heldOrTapped(f2));
    SDL_Event down{};
    down.type = SDL_EVENT_KEY_DOWN;
    down.key.scancode = SDL_SCANCODE_F2;
    input.handleEvent(down);
    CHECK(input.heldOrTapped(f2)); // released before the frame read it
    CHECK_FALSE(input.heldOrTapped(retroz::input::Binding::key(SDL_SCANCODE_F3)));
    input.clearTaps();
    CHECK_FALSE(input.heldOrTapped(f2));

    down.key.repeat = true; // key repeat isn't a new press
    input.handleEvent(down);
    CHECK_FALSE(input.heldOrTapped(f2));
}

TEST_CASE("sticks: a radial deadzone, rescaled, and sensitivity") {
    using retroz::input::shapeStick;
    CHECK(shapeStick({3000, -3000}, 15, 100) == std::array<std::int16_t, 2>{0, 0}); // inside
    CHECK(shapeStick({32767, 0}, 15, 100) == std::array<std::int16_t, 2>{32767, 0});
    // Halfway between the deadzone's edge and full tilt reads as half tilt.
    const auto half = shapeStick({static_cast<std::int16_t>(32767 * 0.575), 0}, 15, 100);
    CHECK(half[0] == doctest::Approx(16384).epsilon(0.01));
    CHECK(shapeStick({static_cast<std::int16_t>(32767 * 0.575), 0}, 15, 200)[0] == 32767);
    const auto diagonal = shapeStick({-32767, 32767}, 15, 100); // clamped to the circle
    CHECK(diagonal[0] == doctest::Approx(-23170).epsilon(0.01));
    CHECK(diagonal[1] == doctest::Approx(23170).epsilon(0.01));
    CHECK(shapeStick({1000, 0}, 0, 100)[0] == 1000);
}

TEST_CASE("the keyboard stick: 8 directions, half tilt while walking") {
    using retroz::input::keyboardStick;
    CHECK(keyboardStick(false, false, false, false, false) == std::array<std::int16_t, 2>{0, 0});
    CHECK(keyboardStick(true, false, false, false, false) ==
          std::array<std::int16_t, 2>{0, -32767});
    CHECK(keyboardStick(false, false, false, true, true) == std::array<std::int16_t, 2>{16384, 0});
    const auto upLeft = keyboardStick(true, false, true, false, false);
    CHECK(upLeft[0] == -23170);
    CHECK(upLeft[1] == -23170);
    CHECK(keyboardStick(true, true, false, false, false) == std::array<std::int16_t, 2>{0, 0});
}

TEST_CASE("player 1's extra keys: Q and W for L2 and R2, I J K L for the right stick") {
    const auto p1 = retroz::config::defaultPlayers()[0];
    CHECK(p1[Control::L2] == Binding::key(SDL_SCANCODE_Q));
    CHECK(p1[Control::R2] == Binding::key(SDL_SCANCODE_W));
    CHECK(p1[Control::L3].empty());
    CHECK(p1[Control::R3].empty());
    CHECK(p1[Control::RightStickUp] == Binding::key(SDL_SCANCODE_I));
    CHECK(p1[Control::RightStickDown] == Binding::key(SDL_SCANCODE_K));
    CHECK(p1[Control::RightStickLeft] == Binding::key(SDL_SCANCODE_J));
    CHECK(p1[Control::RightStickRight] == Binding::key(SDL_SCANCODE_L));
    CHECK(input::retroButtonForControl(Control::L3) == RETRO_DEVICE_ID_JOYPAD_L3);
    CHECK(input::retroButtonForControl(Control::RightStickUp) == -1);
}

TEST_CASE("bound keys give L2, R2, L3 and R3, full triggers and the right stick") {
    auto p1 = retroz::config::defaultPlayers()[0];
    p1[Control::R3] = Binding::key(SDL_SCANCODE_KP_3);
    const auto state = input::bindingState(
        p1, keysHeld({SDL_SCANCODE_Q, SDL_SCANCODE_KP_3, SDL_SCANCODE_I, SDL_SCANCODE_L}), 0, true,
        false, false);
    CHECK(state.buttons == (bit(RETRO_DEVICE_ID_JOYPAD_L2) | bit(RETRO_DEVICE_ID_JOYPAD_R3)));
    CHECK(state.triggers[0] == 0x7FFF);
    CHECK(state.triggers[1] == 0);
    // Up and right: a diagonal, at full tilt.
    const auto& right = state.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT];
    CHECK(right[0] == 23170);
    CHECK(right[1] == -23170);
    CHECK(state.sticks[RETRO_DEVICE_INDEX_ANALOG_LEFT] == std::array<std::int16_t, 2>{0, 0});
    // Walking halves the tilt; a player with no device gives nothing.
    CHECK(input::bindingState(p1, keysHeld({SDL_SCANCODE_K}), 0, true, false, true)
              .sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT][1] == 16384);
    p1.device = 0;
    const auto none =
        input::bindingState(p1, keysHeld({SDL_SCANCODE_Q, SDL_SCANCODE_I}), 0, true, false, false);
    CHECK(none.buttons == 0);
    CHECK(none.triggers[0] == 0);
    CHECK(none.sticks[RETRO_DEVICE_INDEX_ANALOG_RIGHT][1] == 0);
}

TEST_CASE("the mouse reaches port 1, and any port given a mouse, gun or pointer") {
    input::InputManager mgr;
    mgr.setPointer({.x = 500, .y = 600, .inside = true, .down = true});
    retroz::config::Settings::Input in;
    in.players[1].coreDevice = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_LIGHTGUN, 0); // a Super Scope
    in.players[2].coreDevice = RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 1);
    mgr.configure(in);
    CHECK(mgr.mousePort(0));
    CHECK(mgr.mousePort(1));
    CHECK_FALSE(mgr.mousePort(2));
    CHECK_FALSE(mgr.mousePort(9));
    mgr.poll();
    CHECK(mgr.state(1, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X) == 500);
    CHECK(mgr.state(2, RETRO_DEVICE_LIGHTGUN, 0, RETRO_DEVICE_ID_LIGHTGUN_SCREEN_X) == 0);
    CHECK(mgr.state(0, RETRO_DEVICE_POINTER, 0, RETRO_DEVICE_ID_POINTER_Y) == 600);
}

TEST_CASE("SDL keys map back to the libretro keys they came from") {
    using retroz::input::retroKeyForScancode;
    using retroz::input::scancodeForRetroKey;
    CHECK(retroKeyForScancode(SDL_SCANCODE_A) == RETROK_a);
    CHECK(retroKeyForScancode(SDL_SCANCODE_RETURN) == RETROK_RETURN);
    CHECK(retroKeyForScancode(SDL_SCANCODE_KP_PLUS) == RETROK_KP_PLUS);
    CHECK(retroKeyForScancode(SDL_SCANCODE_F15) == RETROK_F15);
    CHECK(retroKeyForScancode(SDL_SCANCODE_UNKNOWN) == RETROK_UNKNOWN);
    CHECK(retroKeyForScancode(SDL_SCANCODE_COUNT) == RETROK_UNKNOWN);
    int mapped = 0;
    for (unsigned key = 1; key < RETROK_LAST; ++key) {
        const SDL_Scancode sc = scancodeForRetroKey(key);
        if (sc == SDL_SCANCODE_UNKNOWN) continue;
        CAPTURE(key);
        CHECK(retroKeyForScancode(sc) == key); // so no two share a scancode
        ++mapped;
    }
    CHECK(mapped == 111); // every one scancodeForRetroKey knows
}

TEST_CASE("key events carry libretro's modifiers and the character typed") {
    using retroz::input::characterForKey;
    using retroz::input::retroModifiers;
    CHECK(retroModifiers(SDL_KMOD_NONE) == RETROKMOD_NONE);
    CHECK(retroModifiers(SDL_KMOD_LSHIFT | SDL_KMOD_RCTRL) == (RETROKMOD_SHIFT | RETROKMOD_CTRL));
    CHECK(retroModifiers(SDL_KMOD_LALT | SDL_KMOD_RGUI | SDL_KMOD_NUM | SDL_KMOD_CAPS |
                         SDL_KMOD_SCROLL) == (RETROKMOD_ALT | RETROKMOD_META | RETROKMOD_NUMLOCK |
                                              RETROKMOD_CAPSLOCK | RETROKMOD_SCROLLOCK));
    // SDL's own US layout, as no window has set the keyboard's.
    CHECK(characterForKey(SDL_SCANCODE_A, SDL_KMOD_NONE) == 'a');
    CHECK(characterForKey(SDL_SCANCODE_A, SDL_KMOD_LSHIFT) == 'A');
    CHECK(characterForKey(SDL_SCANCODE_1, SDL_KMOD_LSHIFT) == '!');
    CHECK(characterForKey(SDL_SCANCODE_LEFT, SDL_KMOD_NONE) == 0);
    CHECK(characterForKey(SDL_SCANCODE_LSHIFT, SDL_KMOD_LSHIFT) == 0);
}
