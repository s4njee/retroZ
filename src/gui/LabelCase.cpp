#include "gui/LabelCase.h"

#include <algorithm>
#include <array>
#include <utility>

namespace retroz::gui {
namespace {

// Words that stay in capitals: acronyms, file formats and systems.
constexpr std::array<std::string_view, 50> kAcronyms{
    "API",  "BG",  "BIOS", "BMP", "BPS", "CD",   "CHT",  "CPU", "CRT",   "DL",
    "DR",   "DS",  "FPS",  "FX",  "GB",  "GBA",  "GBC",  "GPL", "GUI",   "HQ",
    "ID",   "IPS", "MD",   "NDS", "NES", "NTSC", "OK",   "OSD", "PAL",   "PAR",
    "PC",   "PNG", "PSX",  "RAM", "RGB", "ROM",  "ROMS", "SFC", "SNES",  "SPC",
    "SRAM", "TV",  "UL",   "UPS", "UR",  "USB",  "VRAM", "WU",  "ZSNES", "ZST",
};

// Names with a case of their own (the same length, so shortcut letters keep their index).
constexpr std::array<std::pair<std::string_view, std::string_view>, 12> kNames{{
    {"BLACKBIRD", "Blackbird"},
    {"ESC", "Esc"},
    {"HIROM", "HiROM"},
    {"LIBRETRO", "libretro"},
    {"LINUX", "Linux"},
    {"LOROM", "LoROM"},
    {"MAC", "Mac"},
    {"NACH", "Nach"},
    {"RETROZ", "retroZ"},
    {"WIN32", "Win32"},
    {"WINDOWS", "Windows"},
    {"ZSKNIGHT", "ZSKnight"},
}};

bool isUpper(char c) { return c >= 'A' && c <= 'Z'; }
bool isLower(char c) { return c >= 'a' && c <= 'z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isWordChar(char c) { return isUpper(c) || isLower(c) || isDigit(c) || c == '\''; }
char lower(char c) { return isUpper(c) ? static_cast<char>(c - 'A' + 'a') : c; }
char upper(char c) { return isLower(c) ? static_cast<char>(c - 'a' + 'A') : c; }

} // namespace

bool isAcronym(std::string_view word) {
    return std::find(kAcronyms.begin(), kAcronyms.end(), word) != kAcronyms.end();
}

std::string sentenceCase(std::string_view label, bool continues) {
    std::string out(label);
    bool sentenceStart = !continues;
    std::size_t i = 0;
    while (i < out.size()) {
        const char c = out[i];
        if (!isWordChar(c) || c == '\'') {
            if (c == '.' || c == '!' || c == '?') {
                // A full stop followed by a space starts a sentence ("2.5" doesn't).
                if (i + 1 < out.size() && out[i + 1] == ' ') sentenceStart = true;
            }
            ++i;
            continue;
        }
        std::size_t end = i;
        while (end < out.size() && isWordChar(out[end])) ++end;
        const std::string_view word(out.data() + i, end - i);
        const bool allCaps = std::none_of(word.begin(), word.end(), isLower);
        const bool hasLetter = std::any_of(word.begin(), word.end(), isUpper);
        const bool hasDigit = std::any_of(word.begin(), word.end(), isDigit);
        const auto name = std::find_if(kNames.begin(), kNames.end(),
                                       [&](const auto& n) { return n.first == word; });
        if (name != kNames.end()) {
            out.replace(i, name->second.size(), name->second);
        } else if (allCaps && hasLetter && !hasDigit && word.size() > 1 && !isAcronym(word)) {
            for (std::size_t k = i; k < end; ++k) out[k] = lower(out[k]);
            if (sentenceStart) out[i] = upper(out[i]);
        } else if (sentenceStart && isLower(out[i])) {
            out[i] = upper(out[i]);
        }
        sentenceStart = false;
        i = end;
    }
    return out;
}

} // namespace retroz::gui
