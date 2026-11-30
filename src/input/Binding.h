// One control a game button is bound to: a key, a gamepad button or a gamepad stick
// direction. Free of SDL types so the config and GUI layers can use it; codes are SDL's.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace retroz::input {

struct Binding {
    enum class Kind : std::uint8_t { None, Key, PadButton, PadAxis };
    Kind kind = Kind::None;
    int code = 0;          // SDL_Scancode, SDL_GamepadButton or SDL_GamepadAxis
    int pad = 0;           // gamepad slot (0 = the first connected pad), for pad bindings
    bool negative = false; // axis direction

    static Binding key(int scancode) { return {Kind::Key, scancode, 0, false}; }
    static Binding button(int pad, int button) { return {Kind::PadButton, button, pad, false}; }
    static Binding axis(int pad, int axis, bool negative) {
        return {Kind::PadAxis, axis, pad, negative};
    }

    bool empty() const { return kind == Kind::None; }
    bool operator==(const Binding&) const = default;

    // For the config file: "", "key 27", "pad 1 button 0", "pad 1 axis 1 -".
    std::string serialize() const;
    static std::optional<Binding> parse(std::string_view text);

    // The three-character name the GUI's key boxes show (ScanCodeListing): "ESC", " A ",
    // "UP ", "1A " (pad 1's south button), "1LU" (pad 1's left stick up), "---" for none.
    std::string shortName() const;
};

} // namespace retroz::input
