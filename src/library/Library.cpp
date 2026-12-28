#include "library/Library.h"

#include "library/Fields.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <miniz.h>

#include <algorithm>
#include <format>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::library {
namespace {

// Rebuild old indexes so unclaimed discs are classified with PC Engine CD support.
constexpr std::string_view kFirstLine = "retroz-library 2\n";

std::uint32_t crc32(std::string_view text) {
    return static_cast<std::uint32_t>(
        mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(text.data()), text.size()));
}

bool knownConsole(std::string_view key) {
    return key.empty() || key == kSwitch ||
           std::ranges::find(systems::all(), key, &systems::System::key) != systems::all().end();
}

bool staysInside(const fs::path& relative) {
    return !relative.empty() && relative.is_relative() && !relative.has_root_path() &&
           std::ranges::none_of(relative, [](const fs::path& part) { return part == ".."; });
}

std::optional<Game> parseGame(std::string_view line, std::size_t folders) {
    Game game;
    if (!number(take(line, '\t'), game.folder) || game.folder >= folders) return std::nullopt;
    game.console = take(line, '\t');
    if (!knownConsole(game.console)) return std::nullopt;
    if (!number(take(line, '\t'), game.size)) return std::nullopt;
    if (!number(take(line, '\t'), game.modified)) return std::nullopt;
    const auto local = take(line, '\t');
    if (local != "0" && local != "1") return std::nullopt;
    game.local = local == "1";
    const auto relative = unescaped(line);
    if (!relative) return std::nullopt;
    game.relative = platform::pathFromUtf8(*relative);
    if (!staysInside(game.relative)) return std::nullopt;
    return game;
}

fs::path tidy(const fs::path& folder) {
    fs::path out = folder.lexically_normal();
    if (!out.has_filename() && out != out.root_path()) out = out.parent_path();
    return out;
}

bool contains(const fs::path& outer, const fs::path& inner) {
    const auto [o, i] = std::ranges::mismatch(outer, inner);
    return o == outer.end();
}

} // namespace

std::string Game::title() const { return platform::pathToUtf8(systems::gameName(relative)); }

fs::path Index::pathOf(const Game& game) const { return folders.at(game.folder) / game.relative; }

std::string serialize(const Index& index) {
    std::string out(kFirstLine);
    for (const auto& folder : index.folders) {
        out += std::format("folder\t{}\n", escaped(platform::pathToUtf8(folder)));
    }
    for (const auto& g : index.games) {
        out += std::format("game\t{}\t{}\t{}\t{}\t{}\t{}\n", g.folder, g.console, g.size,
                           g.modified, g.local ? 1 : 0, escaped(platform::pathToUtf8(g.relative)));
    }
    return out + std::format("end\t{:08x}\n", crc32(out));
}

std::optional<Index> parseIndex(std::string_view text) {
    if (!text.starts_with(kFirstLine) || !text.ends_with('\n')) return std::nullopt;
    const auto last = text.rfind('\n', text.size() - 2) + 1;
    auto end = text.substr(last, text.size() - last - 1);
    std::uint32_t crc = 0;
    if (take(end, '\t') != "end" || !number(end, crc, 16) || crc != crc32(text.substr(0, last))) {
        return std::nullopt;
    }
    Index index;
    auto rest = text.substr(kFirstLine.size(), last - kFirstLine.size());
    while (!rest.empty()) {
        auto line = take(rest, '\n');
        const auto kind = take(line, '\t');
        if (kind == "folder") {
            const auto folder = unescaped(line);
            if (!folder) return std::nullopt;
            index.folders.push_back(platform::pathFromUtf8(*folder));
        } else if (kind == "game") {
            auto game = parseGame(line, index.folders.size());
            if (!game) return std::nullopt;
            index.games.push_back(std::move(*game));
        } else {
            return std::nullopt;
        }
    }
    return index;
}

std::optional<Index> loadIndex(const fs::path& file) {
    const auto bytes = file::readAll(file);
    if (!bytes) return std::nullopt;
    return parseIndex({reinterpret_cast<const char*>(bytes->data()), bytes->size()});
}

std::string saveIndex(const Index& index, const fs::path& file) {
    const std::string text = serialize(index);
    return file::writeAtomic(file,
                             {reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
}

Index withFolders(const Index& index, std::span<const fs::path> folders) {
    Index out{{folders.begin(), folders.end()}, {}};
    for (std::size_t to = 0; to < folders.size(); ++to) {
        const auto from = std::ranges::find(index.folders, folders[to]) - index.folders.begin();
        for (const auto& game : index.games) {
            if (game.folder != static_cast<std::size_t>(from)) continue;
            out.games.push_back(game);
            out.games.back().folder = to;
        }
    }
    return out;
}

bool addFolder(std::vector<std::string>& folders, const fs::path& folder) {
    const fs::path added = tidy(folder);
    if (added.empty()) return false;
    const auto path = [](const std::string& f) { return tidy(platform::pathFromUtf8(f)); };
    if (std::ranges::any_of(folders, [&](const auto& f) { return contains(path(f), added); })) {
        return false;
    }
    std::erase_if(folders, [&](const auto& f) { return contains(added, path(f)); });
    folders.push_back(platform::pathToUtf8(added));
    return true;
}

bool removeFolder(std::vector<std::string>& folders, const fs::path& folder) {
    return std::erase_if(folders, [&](const auto& f) {
               return tidy(platform::pathFromUtf8(f)) == tidy(folder);
           }) > 0;
}

} // namespace retroz::library
