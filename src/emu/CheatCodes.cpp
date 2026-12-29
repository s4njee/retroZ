#include "emu/CheatCodes.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace retroz::emu {
namespace {

using systems::SystemId;

bool isHex(std::string_view s) {
    return !s.empty() &&
           std::ranges::all_of(s, [](unsigned char c) { return std::isxdigit(c) != 0; });
}

// Hex digits with dashes at the given positions (Game Genie codes).
bool isDashedHex(std::string_view s, std::initializer_list<std::size_t> dashes) {
    for (std::size_t i = 0; i < s.size(); ++i) {
        const bool dash = std::ranges::find(dashes, i) != dashes.end();
        if (dash ? s[i] != '-' : std::isxdigit(static_cast<unsigned char>(s[i])) == 0) return false;
    }
    return true;
}

// The parts of a code: split on "+", and on spaces, commas and semicolons.
std::vector<std::string> tokens(std::string_view text) {
    std::vector<std::string> out;
    std::string current;
    for (const char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (ch == '+' || ch == ',' || ch == ';' || std::isspace(c) != 0) {
            if (!current.empty()) out.push_back(std::exchange(current, {}));
        } else {
            current.push_back(static_cast<char>(std::toupper(c)));
        }
    }
    if (!current.empty()) out.push_back(current);
    return out;
}

using PartType = std::optional<std::string>;

PartType snesPart(std::string_view p) {
    if (p.size() == 9 && isDashedHex(p, {4})) return "GAME GENIE";
    if (p.size() == 8 && isHex(p)) return "PAR";
    if (p.size() == 9 && p[6] == ':' && isHex(p.substr(0, 6)) && isHex(p.substr(7))) return "PAR";
    return std::nullopt;
}

PartType nesPart(std::string_view p) {
    // Mesen's checks, in its order: AAAA:VV, AAAA?CC:VV, then Game Genie before PAR.
    if (p.size() == 7 && p[4] == ':' && isHex(p.substr(0, 4)) && isHex(p.substr(5)))
        return "RAM CODE";
    if (p.size() == 10 && p[4] == '?' && p[7] == ':' && isHex(p.substr(0, 4)) &&
        isHex(p.substr(5, 2)) && isHex(p.substr(8)))
        return "RAM CODE";
    constexpr std::string_view kGenie = "APZLGITYEOXUKSVN";
    if ((p.size() == 6 || p.size() == 8) &&
        std::ranges::all_of(p, [&](char c) { return kGenie.find(c) != std::string_view::npos; }))
        return "GAME GENIE";
    if (p.size() == 8 && isHex(p)) return "PAR";
    return std::nullopt;
}

PartType gbPart(std::string_view p) {
    if ((p.size() == 7 && isDashedHex(p, {3})) || (p.size() == 11 && isDashedHex(p, {3, 7})))
        return "GAME GENIE";
    if (p.size() == 8 && isHex(p)) return "GAMESHARK";
    return std::nullopt;
}

PartType sega8BitPart(std::string_view p) {
    if ((p.size() == 7 && isDashedHex(p, {3})) || (p.size() == 11 && isDashedHex(p, {3, 7})))
        return "GAME GENIE";
    if ((p.size() == 9 && isDashedHex(p, {4})) ||
        (p.size() == 7 && p[4] == ':' && isHex(p.substr(0, 4)) && isHex(p.substr(5))))
        return "PAR";
    return std::nullopt;
}

// Systems whose codes are address/value pairs of hex numbers (GBA, PlayStation, N64): the
// halves can be typed with a space, a "+" (RetroArch's GBA files) or nothing between them.
// `secondSizes` are the value lengths allowed.
std::optional<std::vector<std::pair<std::string, std::size_t>>>
pairs(const std::vector<std::string>& toks, std::initializer_list<std::size_t> secondSizes) {
    std::vector<std::pair<std::string, std::size_t>> out; // part, value length
    const auto allowed = [&](std::size_t n) {
        return std::ranges::find(secondSizes, n) != secondSizes.end();
    };
    for (std::size_t i = 0; i < toks.size(); ++i) {
        const auto& t = toks[i];
        if (!isHex(t)) return std::nullopt;
        if (t.size() > 8 && allowed(t.size() - 8)) {
            out.emplace_back(t.substr(0, 8) + " " + t.substr(8), t.size() - 8);
        } else if (t.size() == 8 && i + 1 < toks.size() && isHex(toks[i + 1]) &&
                   allowed(toks[i + 1].size())) {
            out.emplace_back(t + " " + toks[i + 1], toks[i + 1].size());
            ++i;
        } else {
            return std::nullopt;
        }
    }
    return out;
}

// A line of an encrypted Action Replay code for the GameCube: 1A2B-3C4D-5E6F7, in the letters
// and digits such codes use (no I, L, O or S).
bool encryptedActionReplay(std::string_view p) {
    constexpr std::string_view kDigits = "0123456789ABCDEFGHJKMNPQRTUVWXYZ";
    if (p.size() != 15 || p[4] != '-' || p[9] != '-') return false;
    return std::ranges::count_if(
               p, [&](char c) { return kDigits.find(c) != std::string_view::npos; }) == 13;
}

CheckedCode join(std::vector<std::string> parts, std::string type) {
    CheckedCode c;
    for (const auto& p : parts) c.code += (c.code.empty() ? "" : "+") + p;
    c.parts = std::move(parts);
    c.type = std::move(type);
    return c;
}

std::optional<CheckedCode> sega16BitCode(std::vector<std::string> parts) {
    constexpr std::string_view alphabet = "ABCDEFGHJKLMNPRSTVWXYZ0123456789";
    std::string type;
    for (auto& part : parts) {
        const std::string_view p = part;
        if (p.size() == 9 && p[4] == '-' &&
            p.substr(0, 4).find_first_not_of(alphabet) == std::string_view::npos &&
            p.substr(5).find_first_not_of(alphabet) == std::string_view::npos) {
            if (type.empty()) type = "GAME GENIE";
            continue;
        }
        const auto address = p.substr(0, 6);
        const auto value = p.substr(p.size() > 6 && p[6] == ':' ? 7 : address.size());
        if (!isHex(address) || (value.size() != 2 && value.size() != 4) || !isHex(value))
            return std::nullopt;
        part = std::string(address) + (value.size() == 2 ? ":00" : ":") + std::string(value);
        if (type.empty()) type = "PAR";
    }
    return join(std::move(parts), std::move(type));
}

} // namespace

std::optional<CheckedCode> checkCode(std::optional<SystemId> system, std::string_view text) {
    const auto toks = tokens(text);
    if (toks.empty()) return std::nullopt;
    if (!system) {
        std::string code;
        for (const char ch : text) {
            if (ch != '\n' && ch != '\r')
                code.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
        }
        return join({code}, "CODE");
    }

    PartType (*single)(std::string_view) = nullptr;
    switch (*system) {
    case SystemId::Genesis:
    case SystemId::SegaCD:
    case SystemId::Sega32X: return sega16BitCode(toks);
    case SystemId::MasterSystem:
    case SystemId::GameGear: single = sega8BitPart; break;
    case SystemId::PCE:
    case SystemId::NGP:
    case SystemId::WonderSwan:
    case SystemId::VirtualBoy:
    case SystemId::Atari2600:
    case SystemId::Atari7800:
    case SystemId::Lynx:
    case SystemId::PCECD: return std::nullopt; // libretro cheat callbacks are stubs
    case SystemId::Saturn:
    case SystemId::Dreamcast:
    case SystemId::PS2:
    case SystemId::N3DS:
    case SystemId::Arcade: return std::nullopt;
    case SystemId::PSP:                       // PPSSPP reads its own CWCheat files.
    case SystemId::WiiU: return std::nullopt; // Cemu has graphic packs instead.
    case SystemId::SNES: single = snesPart; break;
    case SystemId::NES: single = nesPart; break;
    case SystemId::GB:
    case SystemId::GBC: single = gbPart; break;
    case SystemId::GBA: {
        const auto found = pairs(toks, {8, 4});
        if (!found) return std::nullopt;
        std::vector<std::string> parts;
        for (const auto& [part, valueSize] : *found) parts.push_back(part);
        return join(std::move(parts), found->front().second == 8 ? "GAMESHARK/AR" : "CODEBREAKER");
    }
    case SystemId::PSX:
    case SystemId::N64: {
        const auto found = pairs(toks, {4});
        if (!found) return std::nullopt;
        std::vector<std::string> parts;
        for (const auto& [part, valueSize] : *found) parts.push_back(part);
        return join(std::move(parts), "GAMESHARK");
    }
    case SystemId::NDS: {
        // Action Replay DS: lines of two 8-digit words (melonDS DS's AREngine).
        const auto found = pairs(toks, {8});
        if (!found) return std::nullopt;
        std::vector<std::string> parts;
        for (const auto& [part, valueSize] : *found) parts.push_back(part);
        return join(std::move(parts), "ACTION REPLAY");
    }
    case SystemId::GameCube:
    case SystemId::Wii: {
        // "AR:0412..." and "AR 0412...".
        auto lines = toks;
        bool actionReplay = false;
        if (lines.front() == "AR" || lines.front() == kActionReplayPrefix) {
            lines.erase(lines.begin());
            actionReplay = true;
        } else if (lines.front().starts_with(kActionReplayPrefix)) {
            lines.front().erase(0, kActionReplayPrefix.size());
            actionReplay = true;
        }
        if (lines.empty()) return std::nullopt;
        if (std::ranges::all_of(lines, encryptedActionReplay)) {
            return join(std::move(lines), "ACTION REPLAY");
        }
        // Both formats have lines of two 8-digit words.
        const auto found = pairs(lines, {8});
        if (!found) return std::nullopt;
        std::vector<std::string> parts;
        for (const auto& [part, valueSize] : *found) parts.push_back(part);
        auto code = join(std::move(parts), actionReplay ? "ACTION REPLAY" : "GECKO");
        if (actionReplay) code.code.insert(0, kActionReplayPrefix);
        return code;
    }
    }
    if (!single) return std::nullopt;
    std::string type;
    for (const auto& t : toks) {
        const auto partType = single(t);
        if (!partType) return std::nullopt;
        if (type.empty()) type = *partType;
    }
    return join(toks, type);
}

std::string_view codeFormats(std::optional<SystemId> system) {
    if (!system) return "WHAT THE CORE ACCEPTS";
    switch (*system) {
    case SystemId::Genesis:
    case SystemId::SegaCD:
    case SystemId::Sega32X:
    case SystemId::MasterSystem:
    case SystemId::GameGear: return "GAME GENIE AND PAR";
    case SystemId::PCE:
    case SystemId::NGP:
    case SystemId::WonderSwan:
    case SystemId::VirtualBoy:
    case SystemId::Atari2600:
    case SystemId::Atari7800:
    case SystemId::Lynx:
    case SystemId::PCECD: return "USE RAM CHEATS";
    case SystemId::Saturn:
    case SystemId::Dreamcast:
    case SystemId::N3DS: return "CHEAT CODES UNAVAILABLE";
    case SystemId::Arcade: return "USE FBNEO CHEAT FILES";
    case SystemId::PS2: return "USE THE CORE'S PNACH FILES";
    case SystemId::PSP: return "USE PPSSPP CWCHEAT FILES";
    case SystemId::WiiU: return "USE CEMU GRAPHIC PACKS";
    case SystemId::SNES: return "GAME GENIE AND PAR";
    case SystemId::NES: return "GAME GENIE, PAR, AAAA:VV";
    case SystemId::GB:
    case SystemId::GBC: return "GAME GENIE AND GAMESHARK";
    case SystemId::GBA: return "GS, AR AND CODEBREAKER";
    case SystemId::PSX:
    case SystemId::N64: return "GAMESHARK";
    case SystemId::NDS: return "ACTION REPLAY DS";
    case SystemId::GameCube:
    case SystemId::Wii: return "GECKO, AR:ACTION REPLAY";
    }
    return {};
}

bool isActionReplay(std::string_view code) {
    return code.starts_with(kActionReplayPrefix) || code.find('-') != std::string_view::npos;
}

bool corePartsSeparately(std::optional<SystemId> system) {
    return system == SystemId::NES || system == SystemId::Sega32X;
}

} // namespace retroz::emu
