#include "libretro/CoreOptions.h"

#include <doctest.h>

#include <string>

using retroz::CoreOptions;

TEST_CASE("v0 variables: first value is the default") {
    const retro_variable vars[] = {
        {"core_region", "Region; Auto|NTSC|PAL"},
        {"core_frameskip", "Frameskip ;  0 | 1 | 2 "},
        {nullptr, nullptr},
    };
    CoreOptions o;
    o.setFromVariables(vars);

    REQUIRE(o.all().size() == 2);
    CHECK(std::string(o.get("core_region")) == "Auto");
    CHECK(o.find("core_region")->description == "Region");
    CHECK(o.find("core_frameskip")->values == std::vector<std::string>{"0", "1", "2"});
    CHECK(o.get("missing") == nullptr);
}

TEST_CASE("v1 definitions honor default_value") {
    retro_core_option_definition defs[2] = {};
    defs[0].key = "core_palette";
    defs[0].desc = "Palette";
    defs[0].values[0] = {"default", "Default"};
    defs[0].values[1] = {"vivid", "Vivid"};
    defs[0].default_value = "vivid";

    CoreOptions o;
    o.setFromDefinitions(defs);
    CHECK(std::string(o.get("core_palette")) == "vivid");
}

TEST_CASE("v2 definitions keep categories") {
    retro_core_option_v2_definition defs[2] = {};
    defs[0].key = "core_res";
    defs[0].desc = "Resolution";
    defs[0].category_key = "video";
    defs[0].values[0] = {"1x", nullptr};
    defs[0].values[1] = {"2x", nullptr};
    defs[0].default_value = nullptr; // falls back to the first value
    retro_core_options_v2 v2{nullptr, defs};

    CoreOptions o;
    o.setFromV2(v2);
    CHECK(std::string(o.get("core_res")) == "1x");
    CHECK(o.find("core_res")->category == "video");
}

TEST_CASE("set accepts declared values only and flags an update once") {
    const retro_variable vars[] = {{"k", "K; a|b"}, {nullptr, nullptr}};
    CoreOptions o;
    o.setFromVariables(vars);
    CHECK(o.consumeUpdated()); // declaring counts as an update
    CHECK_FALSE(o.consumeUpdated());

    CHECK(o.set("k", "b"));
    CHECK(std::string(o.get("k")) == "b");
    CHECK(o.consumeUpdated());
    CHECK_FALSE(o.consumeUpdated());

    CHECK_FALSE(o.set("k", "zzz"));
    CHECK_FALSE(o.set("nope", "a"));
    CHECK(o.set("k", "b")); // unchanged value: accepted, no update flagged
    CHECK_FALSE(o.consumeUpdated());
}

TEST_CASE("redeclaring options keeps a still-valid user choice") {
    const retro_variable first[] = {{"k", "K; a|b|c"}, {nullptr, nullptr}};
    const retro_variable second[] = {{"k", "K; a|c"}, {"new", "New; x|y"}, {nullptr, nullptr}};
    CoreOptions o;
    o.setFromVariables(first);
    o.set("k", "c");
    o.setFromVariables(second);
    CHECK(std::string(o.get("k")) == "c");
    CHECK(std::string(o.get("new")) == "x");

    o.set("k", "a");
    const retro_variable third[] = {{"k", "K; b|c"}, {nullptr, nullptr}};
    o.setFromVariables(third);
    CHECK(std::string(o.get("k")) == "b"); // "a" no longer valid -> default
}
