#include "util/Log.h"

#include <doctest.h>

#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace rlog = retroz::log;

namespace {

// Captures messages for the duration of a test and restores global logger state afterwards.
struct Capture {
    std::vector<std::pair<rlog::Level, std::string>> messages;
    rlog::SinkId id;
    rlog::Level previousLevel = rlog::level();

    Capture() {
        rlog::setStderrEnabled(false);
        id = rlog::addSink([this](rlog::Level lvl, std::string_view msg) {
            messages.emplace_back(lvl, std::string(msg));
        });
    }
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;
    ~Capture() {
        rlog::removeSink(id);
        rlog::setLevel(previousLevel);
        rlog::setStderrEnabled(true);
    }
};

} // namespace

TEST_CASE("messages below the current level are dropped") {
    Capture cap;
    rlog::setLevel(rlog::Level::Warn);

    rlog::debug("d");
    rlog::info("i");
    rlog::warn("w");
    rlog::error("e");

    REQUIRE(cap.messages.size() == 2);
    CHECK(cap.messages[0] == std::pair{rlog::Level::Warn, std::string("w")});
    CHECK(cap.messages[1] == std::pair{rlog::Level::Error, std::string("e")});
}

TEST_CASE("debug level lets everything through and formats arguments") {
    Capture cap;
    rlog::setLevel(rlog::Level::Debug);

    rlog::debug("frame {} of {}", 3, 60);

    REQUIRE(cap.messages.size() == 1);
    CHECK(cap.messages[0].second == "frame 3 of 60");
}

TEST_CASE("removed sinks stop receiving messages") {
    Capture cap;
    rlog::setLevel(rlog::Level::Info);
    int extra = 0;
    const auto id = rlog::addSink([&](rlog::Level, std::string_view) { ++extra; });

    rlog::info("one");
    rlog::removeSink(id);
    rlog::info("two");

    CHECK(extra == 1);
    CHECK(cap.messages.size() == 2);
}

TEST_CASE("formatLine includes timestamp, padded level and message") {
    CHECK(rlog::formatLine(1.5, rlog::Level::Info, "hello") == "[   1.500] [info ] hello");
    CHECK(rlog::formatLine(0.0, rlog::Level::Error, "x") == "[   0.000] [error] x");
}

TEST_CASE("the log file receives formatted lines") {
    Capture cap; // silences stderr
    rlog::setLevel(rlog::Level::Info);

    std::mt19937 rng(std::random_device{}());
    const auto path = std::filesystem::temp_directory_path() /
                      ("retroz-log-test-" + std::to_string(rng()) + ".log");

    REQUIRE(rlog::openFile(path));
    rlog::info("written to file");
    rlog::closeFile();

    std::ifstream in(path);
    std::stringstream contents;
    contents << in.rdbuf();
    in.close();
    std::filesystem::remove(path);

    CHECK(contents.str().find("[info ] written to file\n") != std::string::npos);
}

TEST_CASE("opening an unwritable log file fails cleanly") {
    const auto bad = std::filesystem::temp_directory_path() / "retroz-no-such-dir" / "x" / "a.log";
    CHECK_FALSE(rlog::openFile(bad));
}
