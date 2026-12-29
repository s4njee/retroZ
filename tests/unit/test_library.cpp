#include "TestUtil.h"

#include "config/Settings.h"
#include "library/Library.h"
#include "library/Scan.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
namespace library = retroz::library;
namespace platform = retroz::platform;
using retroz::test::TempDir;

namespace {

void put(const fs::path& path, const std::string& text = "x") {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

library::ScanResult scan(const library::ScanRequest& request) {
    library::ScanProgress progress;
    auto result = library::scan(request, progress);
    CHECK(progress.found >= result.index.games.size());
    return result;
}

// Path inside the folder -> console.
std::map<std::string, std::string> consoles(const library::Index& index) {
    std::map<std::string, std::string> out;
    for (const auto& game : index.games) out[game.relative.generic_string()] = game.console;
    return out;
}

const library::Game* find(const library::Index& index, const fs::path& relative) {
    const auto it = std::ranges::find(index.games, relative, &library::Game::relative);
    return it == index.games.end() ? nullptr : &*it;
}

library::Index sampleIndex(std::size_t games) {
    library::Index index;
    index.folders = {fs::path("/games"), platform::pathFromUtf8("/disk/J\xC3\xB6rg's\\ROMs")};
    for (std::size_t i = 0; i < games; ++i) {
        index.games.push_back({i % 2,
                               fs::path("snes") / std::format("A game called {} (USA).sfc", i),
                               i % 3 ? "snes" : "", 1'048'576 + i, 1'700'000'000, i % 5 != 0});
    }
    return index;
}

using Results = std::map<std::string, std::string>;

} // namespace

TEST_CASE("library: a folder's name decides its games' console") {
    const TempDir dir;
    put(dir / "snes/Game.sfc");
    put(dir / "snes/Action/Zipped.zip");
    put(dir / "snes/notes.txt");
    put(dir / "gc/Disc.iso");
    put(dir / "GameCube/Disc.rvz");
    put(dir / "Wii/Disc.iso");
    put(dir / "psp/Disc.chd");
    put(dir / "PlayStation/Disc.chd");
    put(dir / "switch/Game.nsp");
    put(dir / "wiiu/Splat/code/Gambit.rpx");
    put(dir / "wiiu/Kart.wua");
    put(dir / "snes/Lost.nes"); // its extension belongs to one console only
    library::ScanRequest request{.folders = {dir.path()}};
    request.identify = [](const fs::path& path) -> library::Contents {
        FAIL("opened " << path);
        return {};
    };
    CHECK(consoles(scan(request).index) == Results{{"snes/Game.sfc", "snes"},
                                                   {"snes/Action/Zipped.zip", "snes"},
                                                   {"gc/Disc.iso", "gamecube"},
                                                   {"GameCube/Disc.rvz", "gamecube"},
                                                   {"Wii/Disc.iso", "wii"},
                                                   {"psp/Disc.chd", "psp"},
                                                   {"PlayStation/Disc.chd", "psx"},
                                                   {"switch/Game.nsp", "switch"},
                                                   {"wiiu/Splat/code/Gambit.rpx", "wiiu"},
                                                   {"wiiu/Kart.wua", "wiiu"},
                                                   {"snes/Lost.nes", "nes"}});

    // The chosen folder can be a console's own.
    request.folders = {dir / "gc"};
    CHECK(consoles(scan(request).index) == Results{{"Disc.iso", "gamecube"}});
}

TEST_CASE("library: consoles are known by their long names too") {
    CHECK(library::consoleForFolder("Nintendo - Gamecube") == "gamecube");
    CHECK(library::consoleForFolder("Nintendo - Super Nintendo Entertainment System") == "snes");
    CHECK(library::consoleForFolder("Nintendo - Nintendo 64 (20260101-000000)") == "n64");
    CHECK(library::consoleForFolder("Nintendo - Game Boy Advance") == "gba");
    CHECK(library::consoleForFolder("Sony - PlayStation Portable") == "psp");
    CHECK(library::consoleForFolder("Nintendo - Wii U") == "wiiu");
    CHECK(library::consoleForFolder("Nintendo - Wii") == "wii");
    CHECK(library::consoleForFolder("Sony PlayStation") == "psx");
    CHECK(library::consoleForFolder("Sega - Mega Drive - Genesis") == "genesis");
    CHECK(library::consoleForFolder("megadrive") == "genesis");
    CHECK(library::consoleForFolder("Sega - Master System - Mark III") == "sms");
    CHECK(library::consoleForFolder("Sega - Saturn") == "saturn");
    CHECK(library::consoleForFolder("Sega - Dreamcast") == "dreamcast");
    for (const char* other : {"", "Nintendo - ", "(USA)", "PSPGamesCollection"}) {
        CHECK(library::consoleForFolder(other).empty());
    }
}

TEST_CASE("library: a game that is there both zipped and unpacked is listed once") {
    const TempDir dir;
    put(dir / "gba/Both.gba");
    put(dir / "gba/Both.zip");
    put(dir / "gba/Zipped.ZIP");
    put(dir / "gba/Both.7z");
    put(dir / "gba/Packed.7z");
    put(dir / "gba/old/Both.zip"); // another folder's
    put(dir / "snes/Odd.nes");
    put(dir / "snes/Odd.zip"); // for another console, so another game
    put(dir / "mixed/Both.sfc");
    put(dir / "mixed/Both.zip");
    library::ScanRequest request{.folders = {dir.path()}};
    request.identify = [](const fs::path& path) -> library::Contents {
        FAIL("opened " << path);
        return {};
    };
    CHECK(consoles(scan(request).index) == Results{{"gba/Both.gba", "gba"},
                                                   {"gba/Zipped.ZIP", "gba"},
                                                   {"gba/Packed.7z", "gba"},
                                                   {"gba/old/Both.zip", "gba"},
                                                   {"snes/Odd.nes", "nes"},
                                                   {"snes/Odd.zip", "snes"},
                                                   {"mixed/Both.sfc", "snes"}});
}

TEST_CASE("library: empty files are left out, unless they are in the cloud") {
    const TempDir dir;
    put(dir / "psp/Stand-in.iso", "");
    put(dir / "psp/Stand-in.zip");
    put(dir / "psp/Away.iso", "");
    library::ScanRequest request{.folders = {dir.path()}};
    request.info = [](const fs::path& path) {
        auto info = platform::fileInfo(path);
        if (info && path.stem() == "Away") info->local = false;
        return info;
    };
    CHECK(consoles(scan(request).index) ==
          Results{{"psp/Stand-in.zip", "psp"}, {"psp/Away.iso", "psp"}});
}

TEST_CASE("library: elsewhere the extension decides, and the contents if consoles share it") {
    const TempDir dir;
    put(dir / "Game.GBA");
    put(dir / "Disc.iso");
    put(dir / "Unclear.chd");
    put(dir / "Photos.zip");
    put(dir / "readme.md");
    put(dir / "Sega.md", std::string(0x100, '\0') + "SEGA GENESIS");
    std::vector<std::string> opened;
    library::ScanRequest request{.folders = {dir.path()}};
    request.identify = [&](const fs::path& path) -> library::Contents {
        opened.push_back(path.filename().string());
        if (path.extension() == ".zip") return {};
        if (path.extension() == ".md") return library::identifyContents(path);
        return {true, path.extension() == ".iso" ? "wii" : ""};
    };
    const auto first = scan(request).index;
    const Results expected{
        {"Game.GBA", "gba"}, {"Disc.iso", "wii"}, {"Unclear.chd", ""}, {"Sega.md", "genesis"}};
    CHECK(consoles(first) == expected);
    std::ranges::sort(opened);
    CHECK(opened == std::vector<std::string>{"Disc.iso", "Photos.zip", "Sega.md", "Unclear.chd",
                                             "readme.md"});

    // The games aren't opened again until they change.
    opened.clear();
    request.previous = first;
    CHECK(consoles(scan(request).index) == expected);
    std::ranges::sort(opened);
    CHECK(opened == std::vector<std::string>{"Photos.zip", "readme.md"});
    opened.clear();
    put(dir / "Disc.iso", "another size");
    scan(request);
    std::ranges::sort(opened);
    CHECK(opened == std::vector<std::string>{"Disc.iso", "Photos.zip", "readme.md"});
}

TEST_CASE("library: contents are read from real files") {
    const TempDir dir;
    std::string disc(0x8000, '\0');
    disc[0x1c] = '\xC2'; // the GameCube's magic number
    disc[0x1d] = '\x33';
    disc[0x1e] = '\x9F';
    disc[0x1f] = '\x3D';
    put(dir / "Disc.iso", disc);
    put(dir / "Broken.zip", "not a zip");
    CHECK(consoles(scan({.folders = {dir.path()}}).index) == Results{{"Disc.iso", "gamecube"}});
}

TEST_CASE("library: a file that isn't downloaded is listed and never opened") {
    const TempDir dir;
    put(dir / "snes/Here.sfc");
    put(dir / "snes/Away.sfc");
    put(dir / "Away.iso");
    put(dir / "zips/Away.zip");
    put(dir / "Away.cue", "FILE \"Named.iso\" BINARY\n");
    put(dir / "Named.iso");
    library::ScanRequest request{.folders = {dir.path()}};
    request.info = [](const fs::path& path) {
        auto info = platform::fileInfo(path);
        if (info && path.stem() == "Away") info->local = false;
        return info;
    };
    std::vector<std::string> opened;
    request.identify = [&](const fs::path& path) -> library::Contents {
        opened.push_back(path.filename().string());
        return {true, "psx"};
    };
    const auto index = scan(request).index;
    CHECK(opened == std::vector<std::string>{"Named.iso"});
    // Named.iso is still listed, because the cue sheet that names it wasn't read.
    CHECK(consoles(index) == Results{{"snes/Here.sfc", "snes"},
                                     {"snes/Away.sfc", "snes"},
                                     {"Away.iso", ""},
                                     {"zips/Away.zip", ""},
                                     {"Away.cue", ""},
                                     {"Named.iso", "psx"}});
    REQUIRE(find(index, "Away.iso"));
    CHECK_FALSE(find(index, "Away.iso")->local);
    CHECK(find(index, "Named.iso")->local);

    // Once it has been downloaded, its contents settle the console.
    request.previous = index;
    request.info = platform::fileInfo;
    opened.clear();
    const auto after = scan(request).index;
    std::ranges::sort(opened);
    CHECK(opened == std::vector<std::string>{"Away.cue", "Away.iso", "Away.zip"});
    CHECK(find(after, "Away.iso")->console == "psx");
    CHECK_FALSE(find(after, "Named.iso"));

    // One that was here and has gone back to the cloud keeps its console.
    request.previous = after;
    request.info = [](const fs::path& path) {
        auto info = platform::fileInfo(path);
        if (info) info->local = info->directory;
        return info;
    };
    opened.clear();
    CHECK(find(scan(request).index, "Away.iso")->console == "psx");
    CHECK(opened.empty());
}

TEST_CASE("library: a disc's tracks aren't games") {
    const TempDir dir;
    put(dir / "psx/Disc.cue",
        "FILE \"Disc (Track 1).bin\" BINARY\nFILE \"DISC (track 2).BIN\" BINARY\n");
    put(dir / "psx/Disc (Track 1).bin");
    put(dir / "psx/Disc (Track 2).bin");
    put(dir / "psx/Single.bin");
    put(dir / "segacd/Away.cue"); // not downloaded, so its track isn't known
    put(dir / "segacd/Away (Track 1).bin");
    put(dir / "genesis/Game.bin");
    library::ScanRequest request{.folders = {dir.path()}};
    request.info = [](const fs::path& path) {
        auto info = platform::fileInfo(path);
        if (info && path.stem() == "Away") info->local = false;
        return info;
    };
    request.identify = [](const fs::path& path) -> library::Contents {
        FAIL("opened " << path);
        return {};
    };
    CHECK(consoles(scan(request).index) == Results{{"psx/Disc.cue", "psx"},
                                                   {"psx/Single.bin", "psx"},
                                                   {"segacd/Away.cue", "segacd"},
                                                   {"genesis/Game.bin", "genesis"}});
}

TEST_CASE("library: a playlist or cue sheet stands for its discs") {
    const TempDir dir;
    put(dir / "psx/Epic.m3u", "#EXTM3U\r\nEpic (Disc 1).CUE\r\n  discs/Epic (Disc 2).chd  \r\n");
    put(dir / "psx/Epic (Disc 1).cue",
        "FILE \"Epic (Disc 1).iso\" BINARY\n  TRACK 01 MODE2/2352\n");
    put(dir / "psx/Epic (Disc 1).iso");
    put(dir / "psx/discs/Epic (Disc 2).chd");
    put(dir / "psx/Plain.cue", "\tfile Plain.iso BINARY\n");
    put(dir / "psx/Plain.iso");
    put(dir / "psx/Other.chd");
    // Lists that name themselves or each other stay.
    put(dir / "psx/Loop.m3u", "Loop.m3u\nLoop 2.m3u\n");
    put(dir / "psx/Loop 2.m3u", "Loop.m3u");
    put(dir / "psx/Bad.cue", "FILE\nFILE \nFILE \"\nFILE \"Bad.cue\n");
    CHECK(consoles(scan({.folders = {dir.path()}}).index) == Results{{"psx/Epic.m3u", "psx"},
                                                                     {"psx/Plain.cue", "psx"},
                                                                     {"psx/Other.chd", "psx"},
                                                                     {"psx/Loop.m3u", "psx"},
                                                                     {"psx/Loop 2.m3u", "psx"},
                                                                     {"psx/Bad.cue", "psx"}});
}

TEST_CASE("library: hidden files, media folders and links back up are left out") {
    const TempDir dir;
    put(dir / "nes/Game.nes");
    put(dir / "nes/._Game.nes");
    put(dir / ".trash/Old.nes");
    put(dir / "nes/media/videos/Game.nes");
    put(dir / "downloaded_media/nes/Game.nes");
    std::error_code ec;
    fs::create_directory_symlink(dir.path(), dir / "nes/up", ec); // may need rights on Windows
    CHECK(consoles(scan({.folders = {dir.path()}}).index) == Results{{"nes/Game.nes", "nes"}});
}

TEST_CASE("library: a folder that can't be read keeps its games") {
    const TempDir dir;
    put(dir / "a/One.nes");
    put(dir / "b/Two.gba");
    library::ScanRequest request{.folders = {dir / "a", dir / "b"}};
    request.previous = scan(request).index;
    CHECK(request.previous.games.size() == 2);

    fs::rename(dir / "b", dir / "unplugged");
    fs::remove(dir / "a/One.nes");
    request.folders = {dir / "b", dir / "a"}; // in another order
    const auto result = scan(request);
    CHECK(result.unavailable == std::vector<fs::path>{dir / "b"});
    REQUIRE(result.index.games.size() == 1);
    CHECK(result.index.pathOf(result.index.games[0]) == dir / "b" / "Two.gba");
}

TEST_CASE("library: a subfolder that can't be read keeps its games") {
    const TempDir dir;
    put(dir / "nes/One.nes");
    put(dir / "nes/locked/Two.nes");
    put(dir / "nes/locked 2/Three.nes");
    library::ScanRequest request{.folders = {dir.path()}};
    request.previous = scan(request).index;
    REQUIRE(request.previous.games.size() == 3);

    fs::permissions(dir / "nes/locked", fs::perms::none);
    std::error_code ec;
    const fs::directory_iterator probe(dir / "nes/locked", ec);
    fs::remove_all(dir / "nes/locked 2");
    const auto result = scan(request);
    fs::permissions(dir / "nes/locked", fs::perms::owner_all);
    if (!ec) return; // Windows, or running as root: nothing can be locked this way
    CHECK(result.unreadable == std::vector<fs::path>{dir / "nes/locked"});
    CHECK(consoles(result.index) == Results{{"nes/One.nes", "nes"}, {"nes/locked/Two.nes", "nes"}});
}

TEST_CASE("library: a blocked scan does not prevent rescan or quit") {
    using namespace std::chrono_literals;
    const TempDir dir;
    for (int i = 0; i < 20; ++i) put(dir / std::format("{:02}.iso", i));

    auto scanner = std::make_unique<library::Scanner>();
    CHECK_FALSE(scanner->running());
    CHECK_FALSE(scanner->poll());

    // Simulate a provider which does not complete a file request when cancelled.
    auto reached = std::make_shared<std::promise<std::thread::id>>();
    auto scanThread = reached->get_future();
    auto finished = std::make_shared<std::promise<void>>();
    auto leftProvider = finished->get_future();
    std::promise<void> release;
    const auto blocked = release.get_future().share();
    auto opened = std::make_shared<std::atomic<int>>(0);
    library::ScanRequest request{.folders = {dir.path()}};
    request.identify = [opened, reached, finished, blocked](const fs::path&) -> library::Contents {
        if (opened->fetch_add(1) == 0) {
            reached->set_value(std::this_thread::get_id());
            blocked.wait_for(5s); // keep the test bounded if cancellation regresses
            finished->set_value();
        }
        return {true, "psx"};
    };
    scanner->start(request);
    REQUIRE(scanThread.wait_for(3s) == std::future_status::ready);
    CHECK(scanThread.get() != std::this_thread::get_id());
    CHECK(scanner->running());
    CHECK_FALSE(scanner->poll());
    scanner->cancel();
    CHECK_FALSE(scanner->running());
    CHECK_FALSE(scanner->poll());

    request.identify = [](const fs::path&) -> library::Contents { return {true, "gamecube"}; };
    scanner->start(request);
    std::optional<library::ScanResult> result;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!(result = scanner->poll()) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
    REQUIRE(result);
    CHECK_FALSE(result->cancelled);
    REQUIRE(result->index.games.size() == 20);
    CHECK(result->index.games.front().console == "gamecube");
    CHECK(scanner->found() == 20);
    CHECK_FALSE(scanner->poll());
    scanner.reset();
    CHECK(leftProvider.wait_for(0ms) == std::future_status::timeout);
    release.set_value();
    REQUIRE(leftProvider.wait_for(3s) == std::future_status::ready);
    CHECK(opened->load() == 1);

    library::ScanProgress progress;
    progress.cancel = true;
    CHECK(library::scan(request, progress).cancelled);
}

TEST_CASE("library: repeated requests keep only the latest pending work") {
    using namespace std::chrono_literals;
    library::FileWork<int> work;
    auto entered = std::make_shared<std::array<std::promise<void>, 2>>();
    std::promise<void> release;
    const auto blocked = release.get_future().share();
    for (std::size_t i = 0; i < entered->size(); ++i) {
        auto started = (*entered)[i].get_future();
        work.start([entered, blocked, i](library::FileProgress&) {
            (*entered)[i].set_value();
            blocked.wait_for(5s);
            return 0;
        });
        REQUIRE(started.wait_for(3s) == std::future_status::ready);
    }

    auto supersededRan = std::make_shared<std::atomic<bool>>(false);
    work.start([supersededRan](library::FileProgress&) {
        *supersededRan = true;
        return 1;
    });
    work.start([](library::FileProgress&) { return 2; });
    CHECK_FALSE(work.poll());
    release.set_value();
    std::optional<int> result;
    const auto deadline = std::chrono::steady_clock::now() + 3s;
    while (!(result = work.poll()) && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
    CHECK(result == 2);
    CHECK_FALSE(supersededRan->load());
}

TEST_CASE("library: the index file keeps everything") {
    const TempDir dir;
    auto index = sampleIndex(7);
    const std::string title = "tab\there and\nnew line \xE3\x83\x9E";
    index.games[0].relative = fs::path("folder") / platform::pathFromUtf8(title + ".sfc");
    index.games[1].modified = -5;
    CHECK(index.games[0].title() == title);
    REQUIRE(library::saveIndex(index, dir / "library.index").empty());
    CHECK(library::loadIndex(dir / "library.index") == index);
    CHECK(library::parseIndex(library::serialize({})) == library::Index{});
    CHECK_FALSE(library::loadIndex(dir / "missing"));
}

TEST_CASE("library: a damaged index is refused") {
    const std::string good = library::serialize(sampleIndex(3));
    REQUIRE(library::parseIndex(good));
    for (std::size_t i = 0; i < good.size(); ++i) {
        CHECK_FALSE(library::parseIndex(std::string_view(good).substr(0, i)));
        auto changed = good;
        changed[i] ^= 1;
        CHECK_FALSE(library::parseIndex(changed));
    }
    CHECK_FALSE(library::parseIndex(good + good));

    // Well-formed, but nothing serialize() should be given: not from this version, or edited.
    const auto refused = [](library::Game game) {
        library::Index index{{"/games"}, {std::move(game)}};
        return !library::parseIndex(library::serialize(index));
    };
    CHECK_FALSE(refused({0, "a.sfc", "snes", 1, 1, true}));
    CHECK(refused({1, "a.sfc", "snes", 1, 1, true}));
    CHECK(refused({0, "a.sfc", "megadrive", 1, 1, true}));
    CHECK(refused({0, "../a.sfc", "snes", 1, 1, true}));
    CHECK(refused({0, "", "snes", 1, 1, true}));
#if !defined(_WIN32)
    CHECK(refused({0, "/etc/a.sfc", "snes", 1, 1, true}));
#endif
}

TEST_CASE("library: 5,000 games load in under 50 ms") {
    const TempDir dir;
    const auto index = sampleIndex(5000);
    REQUIRE(library::saveIndex(index, dir / "library.index").empty());
    auto best = std::chrono::steady_clock::duration::max(); // the least disturbed of ten runs
    for (int i = 0; i < 10; ++i) {
        const auto start = std::chrono::steady_clock::now();
        const auto loaded = library::loadIndex(dir / "library.index");
        best = std::min(best, std::chrono::steady_clock::now() - start);
        REQUIRE(loaded);
        REQUIRE(loaded->games.size() == 5000);
    }
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(best).count();
    MESSAGE("5,000 games loaded in " << us << " us");
#ifdef NDEBUG
    CHECK(us < 50'000);
#endif
}

TEST_CASE("library: changing the folders keeps the other folders' games") {
    const auto index = sampleIndex(4);
    const std::vector<fs::path> folders{"/new", index.folders[1]};
    const auto changed = library::withFolders(index, folders);
    CHECK(changed.folders == folders);
    REQUIRE(changed.games.size() == 2);
    CHECK(changed.pathOf(changed.games[0]) == index.pathOf(index.games[1]));
}

TEST_CASE("library: folders are added and removed") {
    std::vector<std::string> folders;
    const fs::path root = fs::temp_directory_path().root_path() / "games";
    const auto text = [](const fs::path& p) { return platform::pathToUtf8(p.lexically_normal()); };
    CHECK(library::addFolder(folders, root / "snes" / ""));
    CHECK(library::addFolder(folders, root / "nes"));
    CHECK_FALSE(library::addFolder(folders, root / "snes"));
    CHECK_FALSE(library::addFolder(folders, root / "snes" / "USA"));
    CHECK_FALSE(library::addFolder(folders, {}));
    CHECK(library::addFolder(folders, root / "snes2"));
    CHECK(folders == std::vector{text(root / "snes"), text(root / "nes"), text(root / "snes2")});

    CHECK(library::removeFolder(folders, root / "nes" / ""));
    CHECK_FALSE(library::removeFolder(folders, root / "nes"));
    // A folder takes the place of those inside it.
    CHECK(library::addFolder(folders, root));
    CHECK(folders == std::vector{text(root)});
}

TEST_CASE("library: folders are kept in retroz.cfg") {
    const TempDir dir;
    const retroz::config::ConfigFile file(dir / "retroz.cfg");
    retroz::config::Settings settings;
    settings.library.folders = {"/games", "/disk/J\xC3\xB6rg = #1 ;ROMs"};
    file.save(settings);
    retroz::config::Settings loaded;
    file.load(loaded);
    CHECK(loaded.library.folders == settings.library.folders);
}
