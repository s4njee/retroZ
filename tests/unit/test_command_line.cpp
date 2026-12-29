#include "app/CommandLine.h"
#include "platform/Platform.h"

#include <doctest.h>

#include <string_view>
#include <vector>

using retroz::parseCommandLine;

namespace {
retroz::ParseResult parse(std::vector<std::string_view> args) { return parseCommandLine(args); }
} // namespace

TEST_CASE("no arguments means no ROM and default options") {
    const auto r = parse({});
    REQUIRE(r.ok());
    CHECK_FALSE(r.options.romPath.has_value());
    CHECK_FALSE(r.options.verbose);
    CHECK_FALSE(r.options.showHelp);
    CHECK_FALSE(r.options.showVersion);
    CHECK(r.options.frames == 0);
    CHECK_FALSE(r.options.headless);
    CHECK_FALSE(r.options.gameMode);
    CHECK_FALSE(r.options.printHash);
    CHECK_FALSE(r.options.corePath.has_value());
}

TEST_CASE("a single positional argument is the ROM path") {
    const auto r = parse({"games/Super Game (USA).sfc"});
    REQUIRE(r.ok());
    REQUIRE(r.options.romPath.has_value());
    CHECK(retroz::platform::pathToUtf8(*r.options.romPath) == "games/Super Game (USA).sfc");
}

TEST_CASE("UTF-8 ROM paths survive the round trip") {
    const auto r = parse({"ロム/ゲーム.sfc"});
    REQUIRE(r.ok());
    CHECK(retroz::platform::pathToUtf8(*r.options.romPath) == "ロム/ゲーム.sfc");
}

TEST_CASE("flags are recognised") {
    const auto r = parse({"-v", "--help", "--version"});
    REQUIRE(r.ok());
    CHECK(r.options.verbose);
    CHECK(r.options.showHelp);
    CHECK(r.options.showVersion);

    CHECK(parse({"--verbose"}).options.verbose);
    CHECK(parse({"-h"}).options.showHelp);
}

TEST_CASE("--frames takes a positive number") {
    CHECK(parse({"--frames", "60"}).options.frames == 60);
    CHECK_FALSE(parse({"--frames"}).ok());
    CHECK_FALSE(parse({"--frames", "0"}).ok());
    CHECK_FALSE(parse({"--frames", "-5"}).ok());
    CHECK_FALSE(parse({"--frames", "12abc"}).ok());
}

TEST_CASE("--core and --save-dir take paths") {
    const auto r = parse({"--core", "cores/snes9x_libretro.so", "--save-dir", "my saves", "g.sfc"});
    REQUIRE(r.ok());
    CHECK(retroz::platform::pathToUtf8(*r.options.corePath) == "cores/snes9x_libretro.so");
    CHECK(retroz::platform::pathToUtf8(*r.options.saveDir) == "my saves");
    CHECK_FALSE(parse({"--core"}).ok());
    CHECK_FALSE(parse({"--save-dir"}).ok());
}

TEST_CASE("--headless needs a ROM and a frame count") {
    CHECK(parse({"--headless", "--frames", "10", "g.sfc"}).ok());
    CHECK_FALSE(parse({"--headless", "--frames", "10"}).ok());
    CHECK_FALSE(parse({"--headless", "g.sfc"}).ok());
    CHECK(parse({"--headless", "--help"}).ok()); // help still works
}

TEST_CASE("--hash is a flag") { CHECK(parse({"--hash"}).options.printHash); }

TEST_CASE("--game-mode can be used without a ROM") {
    const auto r = parse({"--game-mode", "--frames", "60"});
    REQUIRE(r.ok());
    CHECK(r.options.gameMode);
    CHECK(r.options.frames == 60);
    CHECK_FALSE(r.options.romPath.has_value());
}

TEST_CASE("options and the ROM can appear in any order") {
    const auto r = parse({"game.nes", "--verbose"});
    REQUIRE(r.ok());
    CHECK(r.options.verbose);
    CHECK(r.options.romPath.has_value());
}

TEST_CASE("unknown options are rejected with the option named") {
    const auto r = parse({"--frobnicate"});
    CHECK_FALSE(r.ok());
    CHECK(r.error.find("--frobnicate") != std::string::npos);
}

TEST_CASE("a second file argument is rejected") { CHECK_FALSE(parse({"a.sfc", "b.sfc"}).ok()); }

TEST_CASE("-- ends option parsing so files may start with a dash") {
    const auto r = parse({"--", "-weird-name.sfc"});
    REQUIRE(r.ok());
    CHECK(retroz::platform::pathToUtf8(*r.options.romPath) == "-weird-name.sfc");
}

TEST_CASE("a lone dash is treated as a file name") {
    const auto r = parse({"-"});
    REQUIRE(r.ok());
    CHECK(r.options.romPath.has_value());
}

TEST_CASE("usage text names the program and lists options") {
    const auto text = retroz::usageText("retroz");
    CHECK(text.find("Usage: retroz") == 0);
    CHECK(text.find("--verbose") != std::string::npos);
}
