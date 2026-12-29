// Comparing a rendered frame with a golden PNG in tests/golden/. Set RETROZ_UPDATE_GOLDEN=1 to
// (re)write the PNGs after an intended change, then review them. On a mismatch the actual image
// is written next to the build for inspection.
#pragma once

#include "util/Png.h"
#include "video/Frame.h"

#include <SDL3/SDL_stdinc.h>
#include <doctest.h>

#include <filesystem>
#include <string>

namespace retroz::test {

#ifdef RETROZ_VULKAN_GOLDENS
video::Frame presentGolden(const video::Frame& frame);
#endif

inline void checkGolden(const std::string& name, const video::Frame& frame) {
#ifdef RETROZ_VULKAN_GOLDENS
    const auto actual = presentGolden(frame);
#else
    const auto& actual = frame;
#endif
    namespace fs = std::filesystem;
    const fs::path golden = fs::path(RETROZ_GOLDEN_DIR) / (name + ".png");
    const char* update = SDL_getenv("RETROZ_UPDATE_GOLDEN"); // MSVC deprecates std::getenv
    if (update && std::string(update) == "1") {
        fs::create_directories(golden.parent_path());
        REQUIRE(png::write(golden, actual).empty());
        MESSAGE("updated " << golden.string());
        return;
    }
    std::string error;
    const auto expected = png::read(golden, &error);
    REQUIRE_MESSAGE(expected, "missing golden " << golden.string() << ": " << error
                                                << " (run with RETROZ_UPDATE_GOLDEN=1)");
    REQUIRE(expected->width == actual.width);
    REQUIRE(expected->height == actual.height);
    std::size_t diffs = 0;
    std::size_t first = 0;
    for (std::size_t i = 0; i < actual.pixels.size(); ++i) {
        if (actual.pixels[i] != expected->pixels[i]) {
            if (diffs == 0) first = i;
            ++diffs;
        }
    }
    if (diffs != 0) {
        const fs::path out = fs::path(RETROZ_GOLDEN_OUT) / (name + ".png");
        fs::create_directories(out.parent_path());
        png::write(out, actual);
        FAIL_CHECK(name << ": " << diffs << " pixels differ, first at (" << first % actual.width
                        << ", " << first / actual.width << "); actual written to " << out.string());
    }
}

} // namespace retroz::test
