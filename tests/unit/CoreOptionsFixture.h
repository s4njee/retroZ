// Core options as a core like Dolphin declares them (SET_CORE_OPTIONS_V2, with categories), for
// the CORE OPTIONS window's tests.
#pragma once

#include "libretro/CoreOptions.h"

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

// Dolphin's video options as VIDEO's 3D tab sees them: the real keys and values, and the real
// labels of those that have any.
inline void setDolphinVideoOptions(CoreOptions& options) {
    static const std::vector<retro_core_option_v2_definition> defs = [] {
        std::vector<retro_core_option_v2_definition> all;
        const auto def = [&](const char* key, const char* initial,
                             std::initializer_list<retro_core_option_value> values) {
            retro_core_option_v2_definition d{};
            d.key = key;
            d.desc = key;
            d.default_value = initial;
            std::size_t i = 0;
            for (const auto& v : values) d.values[i++] = v;
            all.push_back(d);
        };
        const auto toggle = [&](const char* key, const char* initial) {
            def(key, initial, {{"disabled", nullptr}, {"enabled", nullptr}});
        };
        def("retroz_renderer", "vulkan", {{"opengl", "OpenGL"}, {"vulkan", "Vulkan"}});
        def("dolphin_efb_scale", "1",
            {{"1", "1x Native (640x528)"},
             {"2", "2x Native (1280x1056) for 720p"},
             {"3", "3x Native (1920x1584) for 1080p"},
             {"4", "4x Native (2560x2112) for 1440p"},
             {"5", "5x Native (3200x2640)"},
             {"6", "6x Native (3840x3168) for 4K"}});
        def("dolphin_shader_compilation_mode", "0",
            {{"0", "Synchronous"},
             {"3", "Async (Skip Rendering)"},
             {"1", "Sync (UberShaders)"},
             {"2", "Async (UberShaders)"}});
        toggle("dolphin_wait_for_shaders", "disabled");
        def("dolphin_anti_aliasing", "0",
            {{"0", "None"},
             {"1", "2x MSAA"},
             {"2", "4x MSAA"},
             {"3", "8x MSAA"},
             {"4", "2x SSAA"},
             {"5", "4x SSAA"},
             {"6", "8x SSAA"}});
        def("dolphin_max_anisotropy", "0",
            {{"0", "1x (Off)"}, {"1", "2x"}, {"2", "4x"}, {"3", "8x"}, {"4", "16x"}});
        def("dolphin_force_texture_filtering_mode", "0",
            {{"0", "Default"}, {"1", "Nearest (Sharp)"}, {"2", "Linear (Smooth)"}});
        toggle("dolphin_pixel_lighting", "disabled");
        toggle("dolphin_disable_copy_filter", "enabled");
        toggle("dolphin_force_true_color", "enabled");
        toggle("dolphin_mipmap_detection", "disabled");
        toggle("dolphin_efb_scaled_copy", "enabled");
        toggle("dolphin_disable_fog", "disabled");
        toggle("dolphin_load_custom_textures", "disabled");
        toggle("dolphin_cache_custom_textures", "disabled");
        def("dolphin_aspect_ratio", "3",
            {{"0", "Auto"}, {"1", "Force Wide"}, {"2", "Force Standard"}, {"3", "Stretch"}});
        toggle("dolphin_widescreen_hack", "disabled");
        toggle("dolphin_efb_access_enable", "disabled");
        toggle("dolphin_efb_to_texture", "enabled");
        def("dolphin_texture_cache_accuracy", "128",
            {{"128", "Fast"}, {"512", "Middle"}, {"0", "Safe"}});
        toggle("dolphin_gpu_texture_decoding", "disabled");
        toggle("dolphin_vertex_rounding", "disabled");
        all.push_back({});
        return all;
    }();
    static std::vector<retro_core_option_v2_category> none{{nullptr, nullptr, nullptr}};
    options.setFromV2({none.data(), const_cast<retro_core_option_v2_definition*>(defs.data())});
    options.markLoaded();
}

} // namespace retroz::test
