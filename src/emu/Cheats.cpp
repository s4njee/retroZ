#include "emu/Cheats.h"

#include "util/File.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <map>

namespace retroz::emu {
namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

std::string unquote(std::string_view s) {
    s = trim(s);
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') s = s.substr(1, s.size() - 2);
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 1 < s.size()) ++i;
        out.push_back(s[i]);
    }
    return out;
}

std::string quote(std::string_view s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out.push_back('\\');
        if (c != '\n' && c != '\r') out.push_back(c);
    }
    return out + "\"";
}

std::optional<std::uint32_t> number(const std::string& s) {
    std::uint32_t v = 0;
    std::string_view t = trim(s);
    int base = 10;
    if (t.starts_with("0x") || t.starts_with("0X")) {
        t.remove_prefix(2);
        base = 16;
    }
    const auto [ptr, ec] = std::from_chars(t.data(), t.data() + t.size(), v, base);
    if (ec != std::errc{} || ptr != t.data() + t.size()) return std::nullopt;
    return v;
}

bool truthy(const std::string& s) { return s == "true" || s == "1"; }

} // namespace

std::string serializeCheats(std::span<const Cheat> cheats, const CheatMemory* memory) {
    std::string out = std::format("cheats = {}\n", cheats.size());
    for (std::size_t i = 0; i < cheats.size(); ++i) {
        const Cheat& c = cheats[i];
        out += std::format("\ncheat{}_desc = {}\n", i, quote(c.description));
        out += std::format("cheat{}_code = {}\n", i, quote(c.code));
        out += std::format("cheat{}_enable = {}\n", i, c.enabled ? "true" : "false");
        if (c.ram) {
            // RetroArch: handler 1 is its own RAM writer; size 3/4/5 is 8/16/32 bits.
            const int raSize = c.bytes == 1 ? 3 : c.bytes == 2 ? 4 : 5;
            const auto offset = memory ? memory->offset(c.address) : std::nullopt;
            out += std::format("cheat{}_handler = 1\n", i);
            out += std::format("cheat{}_address = {}\n", i, offset.value_or(c.address));
            out += std::format("cheat{}_retroz_address = 0x{:X}\n", i, c.address);
            out += std::format("cheat{}_value = {}\n", i, c.value);
            out += std::format("cheat{}_memory_search_size = {}\n", i, raSize);
            out += std::format("cheat{}_bytes = {}\n", i, c.bytes);
        }
    }
    return out;
}

std::vector<Cheat> parseCheats(std::string_view text, const CheatMemory* memory) {
    std::map<std::string, std::string, std::less<>> values;
    while (!text.empty()) {
        const auto end = text.find('\n');
        const std::string_view line = trim(text.substr(0, end));
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        if (line.empty() || line.front() == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        values[std::string(trim(line.substr(0, eq)))] = unquote(line.substr(eq + 1));
    }
    std::vector<Cheat> cheats;
    const auto count = values.contains("cheats") ? number(values["cheats"]) : std::nullopt;
    if (!count) return cheats;
    for (std::uint32_t i = 0; i < *count && cheats.size() < kMaxCheats; ++i) {
        const auto key = [&](std::string_view field) {
            return std::format("cheat{}_{}", i, field);
        };
        Cheat c;
        c.description = values[key("desc")];
        c.code = values[key("code")];
        c.enabled = truthy(values[key("enable")]);
        if (values[key("handler")] == "1") {
            c.ram = true;
            if (const auto address = number(values[key("retroz_address")])) {
                c.address = *address;
            } else {
                const auto offset = number(values[key("address")]).value_or(0);
                const auto mapped = memory ? memory->address(offset) : std::nullopt;
                c.address = mapped.value_or(offset);
            }
            c.value = number(values[key("value")]).value_or(0);
            const auto bytes = number(values[key("bytes")]);
            const auto raSize = number(values[key("memory_search_size")]).value_or(3);
            c.bytes = bytes         ? static_cast<int>(std::clamp(*bytes, 1u, 4u))
                      : raSize >= 5 ? 4
                      : raSize == 4 ? 2
                                    : 1;
            c.code.clear();
        } else if (c.code.empty()) {
            continue;
        }
        cheats.push_back(std::move(c));
    }
    return cheats;
}

std::optional<std::vector<Cheat>> parseZsnesCheats(std::span<const std::uint8_t> bytes) {
    if (bytes.empty() || bytes.size() % 28 != 0) return std::nullopt;
    std::vector<Cheat> cheats;
    for (std::size_t off = 0; off < bytes.size() && cheats.size() < kMaxCheats; off += 28) {
        const auto e = bytes.subspan(off, 28);
        // cheatdata: flags, value, 24-bit address, previous value, then the description.
        const std::uint32_t address =
            e[2] | (std::uint32_t{e[3]} << 8u) | (std::uint32_t{e[4]} << 16u);
        Cheat c;
        c.code = std::format("{:06X}{:02X}", address, e[1]);
        c.enabled = (e[0] & 0x04u) == 0;
        for (std::size_t i = 8; i < 28 && e[i] != 0; ++i)
            c.description.push_back(static_cast<char>(e[i]));
        c.description = std::string(trim(c.description));
        cheats.push_back(std::move(c));
    }
    return cheats;
}

std::optional<std::vector<Cheat>> loadCheats(const std::filesystem::path& path,
                                             const CheatMemory* memory) {
    const auto bytes = file::readAll(path);
    if (!bytes) return std::nullopt;
    const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    if (text.find("cheats") != std::string_view::npos) {
        auto cheats = parseCheats(text, memory);
        if (!cheats.empty() || text.find("cheats = 0") != std::string_view::npos) return cheats;
    }
    return parseZsnesCheats(*bytes);
}

std::string saveCheats(const std::filesystem::path& path, std::span<const Cheat> cheats,
                       const CheatMemory* memory) {
    const std::string text = serializeCheats(cheats, memory);
    const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
    return file::writeAtomic(path, std::span(data, text.size()));
}

std::vector<std::string> coreCodes(std::span<const Cheat> cheats, bool splitParts) {
    std::vector<std::string> codes;
    for (const auto& c : cheats) {
        if (!c.enabled || c.ram || c.code.empty()) continue;
        if (!splitParts) {
            codes.push_back(c.code);
            continue;
        }
        std::string_view rest = c.code;
        while (!rest.empty()) {
            const auto plus = rest.find('+');
            const auto part = trim(rest.substr(0, plus));
            if (!part.empty()) codes.emplace_back(part);
            rest = plus == std::string_view::npos ? std::string_view{} : rest.substr(plus + 1);
        }
    }
    return codes;
}

void applyRamCheats(const CheatMemory& memory, std::span<const Cheat> cheats) {
    for (const auto& c : cheats) {
        if (c.enabled && c.ram) memory.write(c.address, c.value, c.bytes);
    }
}

Cheat ramCheat(const CheatMemory& memory, std::size_t offset, std::uint32_t value, int bytes,
               bool upperOnly) {
    Cheat c;
    c.ram = true;
    c.address = memory.address(offset).value_or(0);
    c.bytes = std::clamp(bytes, 1, 4);
    c.value = value;
    if (upperOnly) {
        int top = 0; // the highest non-zero byte, counting from the least significant
        while (top + 1 < c.bytes && (value >> (8u * static_cast<unsigned>(top + 1))) != 0) ++top;
        c.address += static_cast<std::uint32_t>(memory.bigEndian() ? c.bytes - 1 - top : top);
        c.value = (value >> (8u * static_cast<unsigned>(top))) & 0xFFu;
        c.bytes = 1;
    }
    return c;
}

std::vector<std::string> codeEquivalent(std::optional<systems::SystemId> system, const Cheat& cheat,
                                        bool bigEndian) {
    using systems::SystemId;
    std::vector<std::string> codes;
    if (!cheat.ram) return codes;
    for (int b = 0; b < cheat.bytes; ++b) {
        const std::uint32_t a = cheat.address + static_cast<std::uint32_t>(b);
        const int shift = bigEndian ? cheat.bytes - 1 - b : b;
        const std::uint32_t v = (cheat.value >> (8u * static_cast<unsigned>(shift))) & 0xFFu;
        switch (system.value_or(SystemId::SNES)) {
        case SystemId::Genesis:
        case SystemId::SegaCD:
        case SystemId::Sega32X: return {}; // PAR patches can overwrite the neighbouring byte.
        case SystemId::MasterSystem:
        case SystemId::GameGear: codes.push_back(std::format("{:04X}:{:02X}", a, v)); break;
        case SystemId::PCE:
        case SystemId::NGP:
        case SystemId::WonderSwan:
        case SystemId::VirtualBoy:
        case SystemId::Atari2600:
        case SystemId::Atari7800:
        case SystemId::Lynx:
        case SystemId::PCECD:
        case SystemId::Saturn:
        case SystemId::Dreamcast:
        case SystemId::Arcade:
        case SystemId::PS2:
        case SystemId::N3DS:
        case SystemId::PSP: // no frontend-generated cheat codes for these
        case SystemId::WiiU: return {};
        case SystemId::SNES: codes.push_back(std::format("{:06X}{:02X}", a, v)); break;
        case SystemId::NES: codes.push_back(std::format("{:04X}:{:02X}", a, v)); break;
        case SystemId::GB:
        case SystemId::GBC:
            // GameShark: type 01, the value, then the address low byte first. Game Boy Color
            // WRAM banks 2-7 (retroZ's 10000 up) have no address of their own.
            if (a > 0xFFFF) return {};
            codes.push_back(std::format("01{:02X}{:02X}{:02X}", v, a & 0xFFu, a >> 8u));
            break;
        case SystemId::GBA:
            codes.push_back(std::format("3{:07X} 00{:02X}", a & 0x0FFFFFFFu, v));
            break;
        case SystemId::PSX:
            codes.push_back(std::format("30{:06X} 00{:02X}", a & 0xFFFFFFu, v));
            break;
        case SystemId::N64:
            codes.push_back(std::format("80{:06X} 00{:02X}", a & 0xFFFFFFu, v));
            break;
        case SystemId::NDS: // Action Replay DS type 2: an 8-bit write
            codes.push_back(std::format("2{:07X} 000000{:02X}", a & 0x0FFFFFFFu, v));
            break;
        case SystemId::GameCube:
        case SystemId::Wii:                  // Gecko 00: an 8-bit write to 80000000 + the address
            if (a >= 0x82000000u) return {}; // MEM2: out of this code's reach
            codes.push_back(std::format("00{:06X} 000000{:02X}", a & 0x01FFFFFFu, v));
            break;
        }
    }
    return codes;
}

// --- Search ------------------------------------------------------------------------------------

std::uint32_t CheatSearch::mask() const {
    return bytes_ >= 4 ? 0xFFFFFFFFu : (1u << (8u * static_cast<unsigned>(bytes_))) - 1u;
}

std::uint32_t CheatSearch::value(std::span<const std::uint8_t> bytes, std::size_t offset) const {
    std::uint32_t v = 0;
    for (int b = 0; b < bytes_; ++b) {
        const std::size_t at = offset + static_cast<std::size_t>(b);
        const int shift = bigEndian_ ? bytes_ - 1 - b : b;
        if (at < bytes.size()) v |= std::uint32_t{bytes[at]} << (8u * static_cast<unsigned>(shift));
    }
    return v;
}

void CheatSearch::start(const CheatMemory& memory, int bytes) {
    bytes_ = std::clamp(bytes, 1, 4);
    bigEndian_ = memory.bigEndian();
    previous_ = memory.snapshot();
    candidates_.assign(previous_.size(), 0);
    minusOne_.assign(previous_.size(), 0);
    // A value can't start in the last bytes-1 bytes of a region.
    std::size_t start = 0;
    for (const auto& r : memory.regions()) {
        const auto len = r.data.size();
        const auto last = static_cast<std::size_t>(bytes_ - 1);
        if (len > last)
            std::fill_n(candidates_.begin() + static_cast<std::ptrdiff_t>(start), len - last,
                        std::uint8_t{1});
        start += len;
    }
    firstSearch_ = true;
    snapshotPending_ = false;
    recount();
}

void CheatSearch::searchExact(const CheatMemory& memory, std::uint32_t wanted) {
    const auto ram = memory.snapshot();
    if (ram.size() != candidates_.size()) return;
    const std::uint32_t m = mask();
    wanted &= m;
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (!candidates_[i]) continue;
        const std::uint32_t v = value(ram, i);
        const bool exact = v == wanted;
        const bool lessOne = ((v + 1) & m) == wanted;
        if (firstSearch_) {
            candidates_[i] = exact || lessOne;
            minusOne_[i] = !exact && lessOne;
        } else {
            candidates_[i] = minusOne_[i] ? lessOne : exact;
        }
    }
    firstSearch_ = false;
    snapshotPending_ = true;
    waiting_ = true;
    recount();
}

void CheatSearch::searchCompare(const CheatMemory& memory, Compare compare) {
    const auto ram = memory.snapshot();
    if (ram.size() != candidates_.size()) return;
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (!candidates_[i]) continue;
        const std::uint32_t now = value(ram, i);
        const std::uint32_t before = value(previous_, i);
        bool keep = false;
        switch (compare) {
        case Compare::Greater: keep = now > before; break;
        case Compare::Less: keep = now < before; break;
        case Compare::Equal: keep = now == before; break;
        case Compare::NotEqual: keep = now != before; break;
        }
        candidates_[i] = keep;
    }
    snapshotPending_ = true;
    waiting_ = true;
    recount();
}

void CheatSearch::snapshot(const CheatMemory& memory) {
    auto ram = memory.snapshot();
    if (ram.size() == previous_.size()) previous_ = std::move(ram);
    snapshotPending_ = false;
}

void CheatSearch::recount() {
    // The window asks for these on every draw, and a Wii has 88 MB to go through.
    constexpr std::size_t kKeep = 65536;
    count_ = static_cast<std::size_t>(std::ranges::count(candidates_, 1));
    found_.clear();
    if (count_ <= kKeep) found_ = scan(0, count_);
}

std::vector<std::uint32_t> CheatSearch::results(std::size_t first, std::size_t n) const {
    if (found_.size() != count_) return scan(first, n);
    first = std::min(first, count_);
    const auto from = found_.begin() + static_cast<std::ptrdiff_t>(first);
    return {from, from + static_cast<std::ptrdiff_t>(std::min(n, count_ - first))};
}

std::vector<std::uint32_t> CheatSearch::scan(std::size_t first, std::size_t n) const {
    std::vector<std::uint32_t> out;
    std::size_t seen = 0;
    for (std::size_t i = 0; i < candidates_.size() && out.size() < n; ++i) {
        if (!candidates_[i]) continue;
        if (seen++ >= first) out.push_back(static_cast<std::uint32_t>(i));
    }
    return out;
}

} // namespace retroz::emu
