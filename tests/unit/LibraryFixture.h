// A library with made-up games for the view's tests: the pictures are drawn here.
#pragma once

#include "TestUtil.h"
#include "library/Names.h"
#include "library/ui/View.h"
#include "util/Png.h"

#include <doctest.h>

#include <string>
#include <string_view>
#include <vector>

namespace retroz::test {

struct LibraryFixture {
    using Act = library::ui::View::Act;
    using Key = library::ui::Key;

    TempDir dir;
    config::Settings::Library settings;
    std::vector<std::string> log; // what the view asked for
    library::ui::View view{settings, actions()};
    bool scraper = true; // Skyscraper is installed
    LibraryFixture() {
        view.setVideos(true, false);
        view.setScraper(true);
    }

    library::ui::Actions actions() {
        library::ui::Actions a;
        const auto note = [this](const char* what) {
            return [this, what] { log.emplace_back(what); };
        };
        a.play = [this](const library::ui::Item& item) { log.push_back("play " + item.title); };
        a.setFavourite = [this](const library::ui::Item& item, bool on) {
            log.push_back((on ? "favourite " : "unfavourite ") + item.title);
            auto record = item.record;
            record.favourite = on;
            view.setRecord(library::GameKey(item.console, item.path), record);
        };
        a.addFolder = note("add folder");
        a.removeFolder = [this](const std::string& folder) { log.push_back("remove " + folder); };
        a.scan = note("scan");
        a.openGame = note("open game");
        a.classicMenus = note("classic");
        a.checkScraper = [this] { view.setScraper(scraper); };
        a.howToGetScraper = note("how to get Skyscraper");
        a.getMedia = [this](const library::ui::GetChoice& choice) {
            log.push_back("get" + std::string(choice.pictures ? " pictures" : "") +
                          (choice.videos ? " videos" : "") + " for " +
                          std::to_string(view.toGet(choice).size()) + " of " +
                          (choice.console.empty() ? "all" : choice.console));
        };
        a.stopGetting = note("stop getting");
        a.resume = note("resume");
        a.saveState = note("save");
        a.loadState = note("load");
        a.reset = note("reset");
        a.closeGame = note("close");
        return a;
    }

    // A hilly landscape in colors that depend on `seed`.
    std::filesystem::path picture(unsigned seed, unsigned width = 256, unsigned height = 224) {
        const auto path =
            dir.path() / ("picture" + std::to_string(seed) + "x" + std::to_string(width) + ".png");
        // The view may be reading it in the background, and Windows can't replace an open file.
        if (std::filesystem::exists(path)) return path;
        video::Frame f;
        f.width = width;
        f.height = height;
        for (unsigned y = 0; y < height; ++y) {
            for (unsigned x = 0; x < width; ++x) {
                const unsigned hill = height / 2 + ((x * (seed % 3 + 1)) % 96) / 3;
                const unsigned r = (seed * 53) % 160 + 40, g = (seed * 91) % 160 + 40,
                               b = (seed * 37) % 160 + 40;
                const bool sun = x / 8 == 20 + seed % 6 && y / 8 >= 4 && y / 8 < 7;
                f.pixels.push_back(sun        ? 0xFFFFD79Fu
                                   : y < hill ? 0xFF000000u | r / 2 << 16 | g / 2 << 8 | b
                                              : 0xFF000000u | r << 16 | g << 8 | b / 2);
            }
        }
        REQUIRE(png::write(path, f).empty());
        return path;
    }

    static library::ui::Item game(std::string_view console, std::string_view title, int year = 0,
                                  std::string_view genre = {}) {
        library::ui::Item item;
        const std::string extension = console == "snes"  ? ".sfc"
                                      : console == "psx" ? ".chd"
                                                         : ".gb";
        item.path = std::filesystem::path("/games") / console / (std::string(title) + extension);
        item.console = console;
        item.title = title;
        item.key = library::matchKey(title);
        item.media.details.released = year * 10000;
        item.media.details.genre = genre;
        return item;
    }

    std::vector<library::ui::Item> someGames() {
        struct Row {
            std::string_view console, title, genre;
            int year;
        };
        static constexpr Row kRows[] = {
            {"snes", "Ash and Anchor", "Role-playing", 1995},
            {"snes", "Brass Meridian", "Shooter / Vertical", 1993},
            {"snes", "Cinder Valley", "Platform", 1994},
            {"snes", "Comet Courier", "Shooter", 1992},
            {"snes", "Copper Canyon Run", "Racing, Driving", 1993},
            {"snes", "Dunewalker Zero", "Platform", 1995},
            {"snes", "Gale Harbour", "Adventure", 1994},
            {"snes", "Glass Foxes", "Fighting", 1994},
            {"snes", "Hollow Circuit", "Action", 1996},
            {"snes", "Kite Battalion", "Strategy", 0},
            {"snes", "Lantern Keep and the Very Long Way Back Home", "Role-playing", 1995},
            {"snes", "Mossy Depths", "", 0},
            {"psx", "Tin Orchard", "Puzzle", 1998},
            {"psx", "Velvet Static", "Horror", 1999},
            {"gb", "Pocket Tide", "Puzzle", 1991},
        };
        std::vector<library::ui::Item> out;
        unsigned seed = 0;
        for (const auto& row : kRows) {
            auto item = game(row.console, row.title, row.year, row.genre);
            item.media.screenshot = picture(++seed);
            out.push_back(std::move(item));
        }
        out[2].media.details.players = "1-2";
        out[2].media.details.rating = 0.96f;
        out[2].media.cover = picture(40, 200, 280);
        out[2].record.lastPlayed = 1'000'040'000; // 9 Sep 2001, 12:53 UTC
        out[5].record.favourite = true;
        out[13].record.favourite = true;
        out[14].local = false;
        return out;
    }

    const video::Frame& draw(int width = 1280, int height = 800, float scale = 1) {
        drawnAt = scale;
        view.render(width, height, scale);
        view.pictures().waitForAll();
        for (int i = 0; i < 4 && view.render(width, height, scale); ++i) {
        }
        return view.frame();
    }

    // Moves there and clicks, drawing in between as the app does.
    bool click(Act act, std::size_t index = 0, int clicks = 1) {
        const auto at = view.find(act, index);
        if (!at) return false;
        view.mouseMoved(at->first, at->second);
        for (int i = 1; i <= clicks; ++i) {
            view.mousePressed(i);
            view.mouseReleased();
        }
        view.render(static_cast<int>(view.frame().width), static_cast<int>(view.frame().height),
                    drawnAt);
        return true;
    }
    float drawnAt = 1;
};

} // namespace retroz::test
