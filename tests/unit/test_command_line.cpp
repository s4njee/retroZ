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
    CHECK(r.options.smokeFrames == 0);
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

TEST_CASE("--smoke-frames takes a positive number") {
    CHECK(parse({"--smoke-frames", "60"}).options.smokeFrames == 60);
    CHECK_FALSE(parse({"--smoke-frames"}).ok());
    CHECK_FALSE(parse({"--smoke-frames", "0"}).ok());
    CHECK_FALSE(parse({"--smoke-frames", "-5"}).ok());
    CHECK_FALSE(parse({"--smoke-frames", "12abc"}).ok());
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
