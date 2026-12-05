// The devices a core lists for its ports, and fitting their names into the DEVICES window.
#include "emu/Controllers.h"
#include "gui/Utf8.h"

#include <doctest.h>
#include <libretro.h>

#include <array>

namespace emu = retroz::emu;
using emu::ControllerType;

TEST_CASE("controller info is copied port by port, up to its zeroed entry") {
    const std::array<retro_controller_description, 2> pad{{
        {"GameCube Controller", RETRO_DEVICE_JOYPAD},
        {nullptr, RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 0)},
    }};
    const std::array<retro_controller_info, 3> info{{{pad.data(), 2}, {pad.data(), 1}, {}}};
    const auto ports = emu::copyControllerInfo(info.data());
    REQUIRE(ports.size() == 2);
    REQUIRE(ports[0].size() == 2);
    CHECK(ports[0][0] == ControllerType{"GameCube Controller", RETRO_DEVICE_JOYPAD});
    CHECK(ports[0][1].name.empty()); // a null description
    CHECK(ports[1].size() == 1);
    CHECK(emu::copyControllerInfo(nullptr).empty());
}

TEST_CASE("a port's choices leave out NONE's subclasses and add None") {
    const std::array<ControllerType, 3> wii{{
        {"WiiMote (upright)", RETRO_DEVICE_JOYPAD},
        {"WiiMote + Nunchuk", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD, 2)},
        {"Real WiiMote", RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_NONE, 5)},
    }};
    const auto choices = emu::deviceChoices(wii);
    REQUIRE(choices.size() == 3);
    CHECK(choices[1].name == "WiiMote + Nunchuk");
    CHECK(choices[2] == ControllerType{"None", RETRO_DEVICE_NONE});
    // A core's own None isn't doubled; a port with nothing listed has no choices.
    const std::array<ControllerType, 2> snes{
        {{"Disconnected", RETRO_DEVICE_NONE}, {"SNES Joypad", RETRO_DEVICE_JOYPAD}}};
    CHECK(emu::deviceChoices(snes).size() == 2);
    CHECK(emu::deviceChoices({}).empty());
}

TEST_CASE("a port gets the chosen device if listed, else the RetroPad, else the first") {
    const std::array<ControllerType, 3> withPad{
        {{"Pad", RETRO_DEVICE_JOYPAD}, {"Mouse", RETRO_DEVICE_MOUSE}, {"None", RETRO_DEVICE_NONE}}};
    CHECK(emu::resolvePortDevice(withPad, RETRO_DEVICE_MOUSE) == RETRO_DEVICE_MOUSE);
    CHECK(emu::resolvePortDevice(withPad, RETRO_DEVICE_NONE) == RETRO_DEVICE_NONE);
    CHECK(emu::resolvePortDevice(withPad, RETRO_DEVICE_LIGHTGUN) == RETRO_DEVICE_JOYPAD);
    const std::array<ControllerType, 1> subclassOnly{{{"Pad", 0x101}}};
    CHECK(emu::resolvePortDevice(subclassOnly, RETRO_DEVICE_JOYPAD) == 0x101);
    // A core that lists nothing gets the RetroPad, whatever was saved.
    CHECK(emu::resolvePortDevice({}, RETRO_DEVICE_MOUSE) == RETRO_DEVICE_JOYPAD);
}

TEST_CASE("long device names lose their longest words, so similar ones stay apart") {
    using retroz::gui::utf8FitWords;
    CHECK(utf8FitWords("WIIMOTE + NUNCHUK", 38) == "WIIMOTE + NUNCHUK");
    CHECK(utf8FitWords("WIIMOTE + MOTIONPLUS + CLASSIC CONTROLLER PRO", 38) ==
          "WIIMOTE + MOTIONPLUS + CLASSIC .. PRO");
    CHECK(utf8FitWords("WIIMOTE + MOTIONPLUS + CLASSIC CONTROLLER", 38) ==
          "WIIMOTE + MOTIONPLUS + CLASSIC ..");
    // Words cut side by side become one "..".
    CHECK(utf8FitWords("AAAA BBBBBB CCCCCC D", 12) == "AAAA .. D");
    // A single word too long is cut; UTF-8 counts characters, not bytes.
    CHECK(utf8FitWords("SUPERCALIFRAGILISTIC", 5) == "SUPER");
    CHECK(utf8FitWords("ÉÉÉ É", 5) == "ÉÉÉ É");
}
