// Core options as a core like Dolphin declares them (SET_CORE_OPTIONS_V2, with categories), for
// the CORE OPTIONS window's tests.
#pragma once

#include <libretro.h>

#include <initializer_list>
#include <vector>

namespace retroz::test {

// Dolphin-style v2 options: an uncategorized one, then two categories (built at run time, since
// retro_core_option_v2_definition has a fixed-size array of values).
struct V2Options {
    std::vector<retro_core_option_v2_category> categories;
    std::vector<retro_core_option_v2_definition> defs;
    V2Options() {
        categories = {{"graphics", "Graphics", "Rendering"},
                      {"wii", "Wii", "The Wii's settings"},
                      {nullptr, nullptr, nullptr}};
        const auto def = [&](const char* key, const char* desc, const char* info,
                             const char* category, std::initializer_list<const char*> values) {
            retro_core_option_v2_definition d{};
            d.key = key;
            d.desc = desc;
            d.info = info;
            d.category_key = category;
            std::size_t i = 0;
            for (const char* v : values) d.values[i++] = {v, nullptr};
            d.default_value = *values.begin();
            defs.push_back(d);
        };
        def("dolphin_cpu_core", "CPU Core", "Requires core RESTART.", nullptr,
            {"JIT64", "Interpreter"});
        def("dolphin_efb_scale", "Internal Resolution", "Multiply native resolution.", "graphics",
            {"1", "2", "3"});
        def("dolphin_widescreen_hack", "Widescreen Hack", "Stretch to 16:9.", "graphics",
            {"disabled", "enabled"});
        def("dolphin_sensor_bar", "Sensor Bar Position", "Above or below the screen.", "wii",
            {"bottom", "top"});
        // Dolphin's long names (for frontends without categories) and value labels.
        defs[1].desc = "Graphics > Internal Resolution";
        defs[1].desc_categorized = "Internal Resolution";
        defs[1].values[0].label = "1x Native";
        defs[1].values[1].label = "2x Native";
        defs[1].values[2].label = "3x Native";
        defs.push_back({});
    }
    retro_core_options_v2 v2() { return {categories.data(), defs.data()}; }
};

} // namespace retroz::test
