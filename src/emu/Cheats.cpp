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

std::string serializeCheats(std::span<const Cheat> cheats) {
    std::string out = std::format("cheats = {}\n", cheats.size());
    for (std::size_t i = 0; i < cheats.size(); ++i) {
        const Cheat& c = cheats[i];
        out += std::format("\ncheat{}_desc = {}\n", i, quote(c.description));
        out += std::format("cheat{}_code = {}\n", i, quote(c.code));
        out += std::format("cheat{}_enable = {}\n", i, c.enabled ? "true" : "false");
        if (c.ram) {
            // RetroArch: handler 1 is its own RAM writer; size 3/4/5 is 8/16/32 bits.
            const int raSize = c.bytes == 1 ? 3 : c.bytes == 2 ? 4 : 5;
            out += std::format("cheat{}_handler = 1\n", i);
            out += std::format("cheat{}_address = {}\n", i, c.address);
            out += std::format("cheat{}_value = {}\n", i, c.value);
            out += std::format("cheat{}_memory_search_size = {}\n", i, raSize);
            out += std::format("cheat{}_bytes = {}\n", i, c.bytes);
        }
    }
    return out;
}

std::vector<Cheat> parseCheats(std::string_view text) {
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
            c.address = number(values[key("address")]).value_or(0);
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

std::optional<std::vector<Cheat>> loadCheats(const std::filesystem::path& path) {
    const auto bytes = file::readAll(path);
    if (!bytes) return std::nullopt;
    const std::string_view text(reinterpret_cast<const char*>(bytes->data()), bytes->size());
    if (text.find("cheats") != std::string_view::npos) {
        auto cheats = parseCheats(text);
        if (!cheats.empty() || text.find("cheats = 0") != std::string_view::npos) return cheats;
    }
    return parseZsnesCheats(*bytes);
}

std::string saveCheats(const std::filesystem::path& path, std::span<const Cheat> cheats) {
    const std::string text = serializeCheats(cheats);
    const auto* data = reinterpret_cast<const std::uint8_t*>(text.data());
    return file::writeAtomic(path, std::span(data, text.size()));
}

std::vector<std::string> coreCodes(std::span<const Cheat> cheats) {
    std::vector<std::string> codes;
    for (const auto& c : cheats) {
        if (c.enabled && !c.ram && !c.code.empty()) codes.push_back(c.code);
    }
    return codes;
}

void applyRamCheats(std::span<std::uint8_t> ram, std::span<const Cheat> cheats) {
    for (const auto& c : cheats) {
        if (!c.enabled || !c.ram) continue;
        for (int b = 0; b < c.bytes; ++b) {
            const std::size_t at = std::size_t{c.address} + static_cast<std::size_t>(b);
            if (at < ram.size())
                ram[at] = static_cast<std::uint8_t>(c.value >> (8u * static_cast<unsigned>(b)));
        }
    }
}

std::uint32_t displayAddress(std::uint32_t offset, bool snes) {
    return snes ? 0x7E0000u + offset : offset;
}

// --- Search ------------------------------------------------------------------------------------

std::uint32_t CheatSearch::mask() const {
    return bytes_ >= 4 ? 0xFFFFFFFFu : (1u << (8u * static_cast<unsigned>(bytes_))) - 1u;
}

std::uint32_t CheatSearch::read(std::span<const std::uint8_t> ram, std::uint32_t offset) const {
    std::uint32_t v = 0;
    for (int b = 0; b < bytes_; ++b) {
        const std::size_t at = std::size_t{offset} + static_cast<std::size_t>(b);
        if (at < ram.size()) v |= std::uint32_t{ram[at]} << (8u * static_cast<unsigned>(b));
    }
    return v;
}

void CheatSearch::start(std::span<const std::uint8_t> ram, int bytes) {
    bytes_ = std::clamp(bytes, 1, 4);
    previous_.assign(ram.begin(), ram.end());
    candidates_.assign(ram.size(), 1);
    minusOne_.assign(ram.size(), 0);
    // A value can't start in the last bytes-1 bytes.
    for (std::size_t i = ram.size() >= static_cast<std::size_t>(bytes_ - 1)
                             ? ram.size() - static_cast<std::size_t>(bytes_ - 1)
                             : 0;
         i < ram.size(); ++i) {
        candidates_[i] = 0;
    }
    firstSearch_ = true;
    snapshotPending_ = false;
}

void CheatSearch::searchExact(std::span<const std::uint8_t> ram, std::uint32_t value) {
    const std::uint32_t m = mask();
    value &= m;
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (!candidates_[i]) continue;
        const std::uint32_t v = read(ram, static_cast<std::uint32_t>(i));
        const bool exact = v == value;
        const bool lessOne = ((v + 1) & m) == value;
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
}

void CheatSearch::searchCompare(std::span<const std::uint8_t> ram, Compare compare) {
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (!candidates_[i]) continue;
        const std::uint32_t now = read(ram, static_cast<std::uint32_t>(i));
        const std::uint32_t before = previous(static_cast<std::uint32_t>(i));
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
}

void CheatSearch::snapshot(std::span<const std::uint8_t> ram) {
    if (ram.size() == previous_.size()) std::ranges::copy(ram, previous_.begin());
    snapshotPending_ = false;
}

std::size_t CheatSearch::count() const {
    return static_cast<std::size_t>(std::ranges::count(candidates_, 1));
}

std::vector<std::uint32_t> CheatSearch::results(std::size_t first, std::size_t n) const {
    std::vector<std::uint32_t> out;
    std::size_t seen = 0;
    for (std::size_t i = 0; i < candidates_.size() && out.size() < n; ++i) {
        if (!candidates_[i]) continue;
        if (seen++ >= first) out.push_back(static_cast<std::uint32_t>(i));
    }
    return out;
}

} // namespace retroz::emu
