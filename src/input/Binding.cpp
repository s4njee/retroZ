#include "input/Binding.h"

#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_scancode.h>

#include <charconv>
#include <format>
#include <vector>

namespace retroz::input {
namespace {

// ZSNES's ScanCodeListing names (src/linux/sdlintrf.asm), keyed by the SDL scancode of the
// same key. Keys ZSNES's DOS-era table had no name for get one in the same style.
std::string keyName(int scancode) {
    switch (static_cast<SDL_Scancode>(scancode)) {
    case SDL_SCANCODE_ESCAPE: return "ESC";
    case SDL_SCANCODE_1: return " 1 ";
    case SDL_SCANCODE_2: return " 2 ";
    case SDL_SCANCODE_3: return " 3 ";
    case SDL_SCANCODE_4: return " 4 ";
    case SDL_SCANCODE_5: return " 5 ";
    case SDL_SCANCODE_6: return " 6 ";
    case SDL_SCANCODE_7: return " 7 ";
    case SDL_SCANCODE_8: return " 8 ";
    case SDL_SCANCODE_9: return " 9 ";
    case SDL_SCANCODE_0: return " 0 ";
    case SDL_SCANCODE_MINUS: return " - ";
    case SDL_SCANCODE_EQUALS: return " = ";
    case SDL_SCANCODE_BACKSPACE: return "BKS";
    case SDL_SCANCODE_TAB: return "TAB";
    case SDL_SCANCODE_LEFTBRACKET: return " [ ";
    case SDL_SCANCODE_RIGHTBRACKET: return " ] ";
    case SDL_SCANCODE_RETURN: return "RET";
    case SDL_SCANCODE_LCTRL: return "LCT";
    case SDL_SCANCODE_SEMICOLON: return " : ";
    case SDL_SCANCODE_APOSTROPHE: return " \" ";
    case SDL_SCANCODE_GRAVE: return " ~ ";
    case SDL_SCANCODE_LSHIFT: return "LSH";
    case SDL_SCANCODE_BACKSLASH: return " \\ ";
    case SDL_SCANCODE_COMMA: return " , ";
    case SDL_SCANCODE_PERIOD: return " . ";
    case SDL_SCANCODE_SLASH: return " / ";
    case SDL_SCANCODE_RSHIFT: return "RSH";
    case SDL_SCANCODE_KP_MULTIPLY: return " * ";
    case SDL_SCANCODE_LALT: return "LAL";
    case SDL_SCANCODE_SPACE: return "SPC";
    case SDL_SCANCODE_CAPSLOCK: return "CAP";
    case SDL_SCANCODE_NUMLOCKCLEAR: return "NUM";
    case SDL_SCANCODE_SCROLLLOCK: return "SCR";
    case SDL_SCANCODE_KP_7: return "KP7";
    case SDL_SCANCODE_KP_8: return "KP8";
    case SDL_SCANCODE_KP_9: return "KP9";
    case SDL_SCANCODE_KP_MINUS: return "KP-";
    case SDL_SCANCODE_KP_4: return "KP4";
    case SDL_SCANCODE_KP_5: return "KP5";
    case SDL_SCANCODE_KP_6: return "KP6";
    case SDL_SCANCODE_KP_PLUS: return "KP+";
    case SDL_SCANCODE_KP_1: return "KP1";
    case SDL_SCANCODE_KP_2: return "KP2";
    case SDL_SCANCODE_KP_3: return "KP3";
    case SDL_SCANCODE_KP_0: return "KP0";
    case SDL_SCANCODE_KP_PERIOD: return "KP.";
    case SDL_SCANCODE_HOME: return "HOM";
    case SDL_SCANCODE_UP: return "UP ";
    case SDL_SCANCODE_PAGEUP: return "PGU";
    case SDL_SCANCODE_LEFT: return "LFT";
    case SDL_SCANCODE_RIGHT: return "RGT";
    case SDL_SCANCODE_END: return "END";
    case SDL_SCANCODE_DOWN: return "DWN";
    case SDL_SCANCODE_PAGEDOWN: return "PGD";
    case SDL_SCANCODE_INSERT: return "INS";
    case SDL_SCANCODE_DELETE: return "DEL";
    // Not in ZSNES's DOS table.
    case SDL_SCANCODE_RCTRL: return "RCT";
    case SDL_SCANCODE_RALT: return "RAL";
    case SDL_SCANCODE_LGUI: return "LWN";
    case SDL_SCANCODE_RGUI: return "RWN";
    case SDL_SCANCODE_KP_ENTER: return "KPE";
    case SDL_SCANCODE_KP_DIVIDE: return "KP/";
    case SDL_SCANCODE_PRINTSCREEN: return "PRT";
    case SDL_SCANCODE_PAUSE: return "PAU";
    case SDL_SCANCODE_APPLICATION: return "MNU";
    default: break;
    }
    if (scancode >= SDL_SCANCODE_A && scancode <= SDL_SCANCODE_Z) {
        return std::string{' ', static_cast<char>('A' + scancode - SDL_SCANCODE_A), ' '};
    }
    if (scancode >= SDL_SCANCODE_F1 && scancode <= SDL_SCANCODE_F12) {
        return std::format("F{:<2}", scancode - SDL_SCANCODE_F1 + 1);
    }
    // ZSNES showed unnamed codes as hex ("64H").
    return std::format("{:02X}H", static_cast<unsigned>(scancode) & 0xFFu);
}

std::string buttonName(int button) {
    switch (static_cast<SDL_GamepadButton>(button)) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A ";
    case SDL_GAMEPAD_BUTTON_EAST: return "B ";
    case SDL_GAMEPAD_BUTTON_WEST: return "X ";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y ";
    case SDL_GAMEPAD_BUTTON_BACK: return "SL";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "GD";
    case SDL_GAMEPAD_BUTTON_START: return "ST";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R3";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "DU";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "DD";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "DL";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "DR";
    default: return std::format("{:02X}", static_cast<unsigned>(button) & 0xFFu);
    }
}

std::string axisName(int axis, bool negative) {
    switch (static_cast<SDL_GamepadAxis>(axis)) {
    case SDL_GAMEPAD_AXIS_LEFTX: return negative ? "LL" : "LR";
    case SDL_GAMEPAD_AXIS_LEFTY: return negative ? "LU" : "LD";
    case SDL_GAMEPAD_AXIS_RIGHTX: return negative ? "RL" : "RR";
    case SDL_GAMEPAD_AXIS_RIGHTY: return negative ? "RU" : "RD";
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER: return "LT";
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER: return "RT";
    default: return std::format("A{}", axis);
    }
}

std::optional<int> number(std::string_view s) {
    int v = 0;
    const auto [p, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec != std::errc{} || p != s.data() + s.size()) return std::nullopt;
    return v;
}

std::vector<std::string_view> words(std::string_view s) {
    std::vector<std::string_view> out;
    while (!s.empty()) {
        while (!s.empty() && s.front() == ' ') s.remove_prefix(1);
        const auto end = s.find(' ');
        if (!s.empty()) out.push_back(s.substr(0, end));
        s = end == std::string_view::npos ? std::string_view{} : s.substr(end);
    }
    return out;
}

} // namespace

std::string Binding::serialize() const {
    switch (kind) {
    case Kind::None: return "";
    case Kind::Key: return std::format("key {}", code);
    case Kind::PadButton: return std::format("pad {} button {}", pad + 1, code);
    case Kind::PadAxis:
        return std::format("pad {} axis {} {}", pad + 1, code, negative ? '-' : '+');
    }
    return "";
}

std::optional<Binding> Binding::parse(std::string_view text) {
    const auto w = words(text);
    if (w.empty()) return Binding{};
    if (w.size() == 2 && w[0] == "key") {
        const auto c = number(w[1]);
        if (!c || *c <= 0 || *c >= SDL_SCANCODE_COUNT) return std::nullopt;
        return key(*c);
    }
    if (w.size() >= 4 && w[0] == "pad") {
        const auto p = number(w[1]);
        const auto c = number(w[3]);
        if (!p || !c || *p < 1 || *p > 8 || *c < 0) return std::nullopt;
        if (w.size() == 4 && w[2] == "button" && *c < SDL_GAMEPAD_BUTTON_COUNT) {
            return button(*p - 1, *c);
        }
        if (w.size() == 5 && w[2] == "axis" && *c < SDL_GAMEPAD_AXIS_COUNT &&
            (w[4] == "-" || w[4] == "+")) {
            return axis(*p - 1, *c, w[4] == "-");
        }
    }
    return std::nullopt;
}

std::string Binding::shortName() const {
    switch (kind) {
    case Kind::None: return "---";
    case Kind::Key: return keyName(code);
    case Kind::PadButton: return std::to_string(pad + 1).substr(0, 1) + buttonName(code);
    case Kind::PadAxis: return std::to_string(pad + 1).substr(0, 1) + axisName(code, negative);
    }
    return "---";
}

} // namespace retroz::input
