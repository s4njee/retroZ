#include "emu/DolphinCheats.h"

#include "emu/CheatCodes.h"
#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <format>
#include <fstream>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

constexpr std::string_view kBegin = "# retroZ's cheats: rewritten while a game runs\n";
constexpr std::string_view kEnd = "# end of retroZ's cheats\n";

std::uint32_t be32(std::span<const std::uint8_t> b, std::size_t at) {
    return std::uint32_t{b[at]} << 24u | std::uint32_t{b[at + 1]} << 16u |
           std::uint32_t{b[at + 2]} << 8u | std::uint32_t{b[at + 3]};
}

// Six letters and digits, or empty.
std::string idFrom(std::span<const std::uint8_t> bytes) {
    std::string id(bytes.begin(), bytes.end());
    const bool valid =
        std::ranges::all_of(id, [](unsigned char c) { return std::isalnum(c) != 0; });
    return valid ? id : std::string{};
}

// A WAD: its header gives the sizes of the parts before the title metadata, each padded to 64
// bytes.
std::string wadId(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<std::uint8_t, 0x20> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size())) return {};
    const auto padded = [](std::uint32_t size) { return (std::uint64_t{size} + 63) / 64 * 64; };
    const std::uint64_t metadata = padded(be32(header, 0)) + padded(be32(header, 8)) +
                                   padded(be32(header, 16)); // header, certificates, ticket
    std::array<std::uint8_t, 14> title{};                    // title ID, flags, maker
    in.seekg(static_cast<std::streamoff>(metadata + 0x18C));
    if (!in.read(reinterpret_cast<char*>(title.data()), title.size())) return {};
    const std::array<std::uint8_t, 6> id{title[4], title[5],  title[6],
                                         title[7], title[12], title[13]};
    if (auto name = idFrom(id); !name.empty()) return name;
    return std::format("{:08x}{:08x}", be32(title, 0), be32(title, 4));
}

} // namespace

std::string dolphinGameId(const fs::path& game, std::span<const std::uint8_t> ram) {
    const auto extension = file::extensionLower(game);
    if (extension == "dol" || extension == "elf") {
        return "ID-" + platform::pathToUtf8(game.stem());
    }
    if (extension == "wad") return wadId(game);
    // The disc header: the ID, then the Wii's or the GameCube's magic word.
    if (ram.size() < 0x20) return {};
    if (be32(ram, 0x18) != 0x5D1C9EA3u && be32(ram, 0x1C) != 0xC2339F3Du) return {};
    return idFrom(ram.first(6));
}

std::optional<std::string> withDolphinCheats(std::string_view ini,
                                             std::span<const std::string> codes) {
    std::string out(ini);
    if (const auto begin = out.find(kBegin); begin != std::string::npos) {
        const auto end = out.find(kEnd, begin);
        if (end == std::string::npos) return std::nullopt;
        out.erase(begin, end + kEnd.size() - begin);
    }
    if (codes.empty()) return out;

    // Dolphin joins sections of the same name, so the player's own can stay where they are.
    std::string gecko, geckoOn, replay, replayOn;
    for (std::size_t i = 0; i < codes.size(); ++i) {
        const bool actionReplay = isActionReplay(codes[i]);
        const std::string name = std::format("$retroZ {}\n", i + 1);
        std::string lines = codes[i];
        if (lines.starts_with(kActionReplayPrefix)) lines.erase(0, kActionReplayPrefix.size());
        std::ranges::replace(lines, '+', '\n');
        (actionReplay ? replay : gecko) += name + lines + "\n";
        (actionReplay ? replayOn : geckoOn) += name;
    }
    if (!out.empty() && out.back() != '\n') out += '\n';
    out += kBegin;
    if (!gecko.empty()) out += "[Gecko]\n" + gecko + "[Gecko_Enabled]\n" + geckoOn;
    if (!replay.empty()) {
        out += "[ActionReplay]\n" + replay + "[ActionReplay_Enabled]\n" + replayOn;
    }
    out += kEnd;
    return out;
}

std::string writeDolphinCheats(const fs::path& ini, std::span<const std::string> codes) {
    std::error_code ec;
    const bool exists = fs::exists(ini, ec);
    if (ec) return ec.message();
    if (!exists && codes.empty()) return {};
    std::string old;
    if (exists) {
        const auto bytes = file::readAll(ini);
        if (!bytes) return "it can't be read";
        old.assign(bytes->begin(), bytes->end());
    }
    const auto text = withDolphinCheats(old, codes);
    if (!text) return "retroZ's part of it has no end";
    if (*text == old) return {};
    if (text->empty()) {
        fs::remove(ini, ec);
        return ec ? ec.message() : std::string{};
    }
    return file::writeAtomic(
        ini, std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size()));
}

void clearDolphinCheats(const fs::path& folder) {
    std::error_code ec;
    std::vector<fs::path> files; // listed first, since cleaning adds and removes files
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (file::extensionLower(it->path()) == "ini") files.push_back(it->path());
    }
    for (const auto& path : files) {
        if (auto err = writeDolphinCheats(path, {}); !err.empty()) {
            log::warn("Could not take old cheat codes out of {}: {}", platform::pathToUtf8(path),
                      err);
        }
    }
}

} // namespace retroz::emu
