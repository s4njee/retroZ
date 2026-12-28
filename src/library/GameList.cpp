#include "library/GameList.h"

#include <pugixml.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <sstream>
#include <utility>

namespace retroz::library {
namespace {

std::string text(const pugi::xml_node& game, const char* name) {
    std::string_view value = game.child_value(name);
    constexpr std::string_view kSpace = " \t\r\n";
    const auto start = value.find_first_not_of(kSpace);
    if (start == std::string_view::npos) return {};
    return std::string(value.substr(start, value.find_last_not_of(kSpace) - start + 1));
}

// "19911121T000000"
int releaseDate(std::string_view value) {
    int date = 0;
    const auto digits = value.substr(0, 8);
    const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), date);
    if (error != std::errc{} || end != digits.data() + digits.size()) return 0;
    if (digits.size() == 4) date *= 10000;
    if (digits.size() != 4 && digits.size() != 8) return 0;
    const int month = date / 100 % 100;
    const int day = date % 100;
    return date >= 1900'00'00 && date < 2200'00'00 && month <= 12 && day <= 31 ? date : 0;
}

// Not std::from_chars: Apple's library has no floating-point version of it.
float rating(const pugi::xml_node& game) {
    const float value = game.child("rating").text().as_float();
    return value > 0 ? std::min(value, 1.0f) : 0.0f; // also 0 for a NaN
}

} // namespace

GameList parseGameList(std::string_view xml) {
    GameList out;
    pugi::xml_document document;
    const auto result = document.load_buffer(xml.data(), xml.size());
    if (!result) out.error = std::format("{} at byte {}", result.description(), result.offset);
    // ES-DE may write an <alternativeEmulator> beside the <gameList>.
    for (const auto& list : document.children("gameList")) {
        for (const auto& node : list.children()) {
            const std::string_view kind = node.name();
            if (kind != "game" && kind != "folder") continue;
            ListedGame game;
            game.folder = kind == "folder";
            game.path = text(node, "path");
            if (game.path.empty()) continue;
            game.details = {text(node, "name"),
                            text(node, "desc"),
                            text(node, "developer"),
                            text(node, "publisher"),
                            text(node, "genre"),
                            text(node, "players"),
                            releaseDate(text(node, "releasedate")),
                            rating(node)};
            game.video = text(node, "video");
            game.screenshot = text(node, "image");
            game.cover = text(node, "thumbnail");
            game.logo = text(node, "marquee");
            out.games.push_back(std::move(game));
        }
    }
    return out;
}

std::string writeGameList(std::span<const ListedGame> games) {
    pugi::xml_document document;
    auto list = document.append_child("gameList");
    for (const auto& game : games) {
        auto node = list.append_child(game.folder ? "folder" : "game");
        const auto add = [&](const char* name, const std::string& value) {
            if (!value.empty()) node.append_child(name).text().set(value.c_str());
        };
        const auto& details = game.details;
        add("path", game.path);
        add("name", details.name);
        add("desc", details.description);
        add("developer", details.developer);
        add("publisher", details.publisher);
        add("genre", details.genre);
        add("players", details.players);
        if (details.released > 0) {
            add("releasedate", std::format("{:08}T000000", details.released));
        }
        if (details.rating > 0) add("rating", std::format("{}", details.rating));
        add("video", game.video);
        add("image", game.screenshot);
        add("thumbnail", game.cover);
        add("marquee", game.logo);
    }
    std::ostringstream out;
    document.save(out, "  ");
    return std::move(out).str();
}

} // namespace retroz::library
