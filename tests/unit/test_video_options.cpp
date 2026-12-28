#include "CoreOptionsFixture.h"
#include "systems/VideoOptions.h"

#include <doctest.h>

#include <algorithm>
#include <ostream> // doctest prints string_views through it; MSVC needs the full type
#include <set>
#include <string_view>

using namespace retroz;

TEST_CASE("3D settings: the texts fit the window, and no setting is listed twice") {
    std::set<std::string_view> keys;
    const auto fits = [](std::string_view help) {
        if (help.size() <= 38) return true;
        const auto space = help.rfind(' ', 38);
        return space != std::string_view::npos && help.size() - space - 1 <= 38;
    };
    for (const auto& o : systems::videoOptions()) {
        CAPTURE(o.key);
        CHECK(keys.insert(o.key).second);
        CHECK(o.label.size() <= 16);
        CHECK(fits(o.help));
    }
    for (const auto& p : systems::videoPresets()) {
        CAPTURE(p.name);
        CHECK(fits(p.help));
    }
}

TEST_CASE("3D settings: every preset sets the same options, to values Dolphin has") {
    CoreOptions options;
    test::setDolphinVideoOptions(options);
    CHECK(systems::currentPreset(options) == 0); // Dolphin's defaults
    const auto presets = systems::videoPresets();
    for (std::size_t i = 0; i < presets.size(); ++i) {
        CAPTURE(presets[i].name);
        REQUIRE(presets[i].values.size() == presets[0].values.size());
        for (std::size_t k = 0; k < presets[i].values.size(); ++k) {
            const auto& [key, value] = presets[i].values[k];
            CAPTURE(key);
            CHECK(key == presets[0].values[k].first);
            CHECK(options.set(key, value));
        }
        CHECK(systems::currentPreset(options) == static_cast<int>(i));
    }
    options.set("dolphin_efb_scale", "5");
    CHECK(systems::currentPreset(options) == -1);
}

TEST_CASE("3D settings: which ones wait for the game to be loaded again") {
    CoreOptions options;
    test::setDolphinVideoOptions(options);
    options.set("retroz_renderer", "opengl");
    options.markLoaded();
    const auto waits = [&](std::string_view key) {
        return systems::waitsForReload(options, *options.find(key));
    };
    CHECK_FALSE(waits("dolphin_anti_aliasing"));
    options.set("dolphin_anti_aliasing", "2");
    options.set("dolphin_efb_scale", "3"); // Dolphin follows this one while it runs
    CHECK(waits("dolphin_anti_aliasing"));
    CHECK_FALSE(waits("dolphin_efb_scale"));
    options.markLoaded();
    CHECK_FALSE(waits("dolphin_anti_aliasing"));

    // With Vulkan the picture keeps its size, so then the resolution waits too.
    options.set("retroz_renderer", "vulkan");
    options.set("dolphin_efb_scale", "4");
    CHECK(waits("retroz_renderer"));
    CHECK_FALSE(waits("dolphin_efb_scale")); // the game still runs on OpenGL
    options.markLoaded();
    options.set("dolphin_efb_scale", "2");
    CHECK(waits("dolphin_efb_scale"));

    CoreOptions::Option other;
    other.key = "other_option";
    CHECK_FALSE(systems::needsReload(options, other));
    other.info = "Requires core RESTART.";
    CHECK(systems::needsReload(options, other));
}

TEST_CASE("3D settings: values are shown short") {
    CoreOptions options;
    test::setDolphinVideoOptions(options);
    const auto shown = [&](std::string_view key, std::string_view value) {
        REQUIRE(options.set(key, value));
        return systems::videoValue(*options.find(key));
    };
    CHECK(shown("dolphin_efb_scale", "4") == "4x 2560x2112");
    CHECK(shown("dolphin_pixel_lighting", "enabled") == "ON");
    CHECK(shown("dolphin_disable_fog", "disabled") == "OFF");
    CHECK(shown("dolphin_anti_aliasing", "2") == "4x MSAA");
    CHECK(shown("dolphin_shader_compilation_mode", "3") == "Async (Skip)");
}
