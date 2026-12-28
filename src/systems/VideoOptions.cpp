#include "systems/VideoOptions.h"

#include "systems/Systems.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace retroz::systems {
namespace {

// Which of Dolphin's options need a reload was read from its libretro code: Boot.cpp sets them
// all when a game starts, and only those in retro_run (Main.cpp) are set again later.
constexpr std::array kOptions{
    VideoOption{kRendererOption, "RENDERER",
                "WHAT DRAWS THE GAME. VULKAN CAN BE MUCH FASTER THAN OPENGL.", true},
    VideoOption{"dolphin_efb_scale", "RESOLUTION",
                "SHARPER EDGES AND DETAIL. COSTS THE MOST SPEED."},
    VideoOption{"dolphin_anti_aliasing", "ANTI-ALIASING",
                "SMOOTHS EDGES. WITH ASYNC UBERSHADERS, A GAME CAN TAKE A MINUTE TO START.", true},
    VideoOption{"dolphin_max_anisotropy", "ANISOTROPIC",
                "KEEPS FLOORS AND WALLS SHARP AT AN ANGLE. COSTS LITTLE SPEED.", true},
    VideoOption{"dolphin_force_texture_filtering_mode", "TEXTURE FILTER",
                "SMOOTHS OR SHARPENS ALL TEXTURES. DEFAULT IS WHAT THE GAME ASKS FOR.", true},
    VideoOption{"dolphin_pixel_lighting", "PIXEL LIGHTING",
                "SMOOTHER LIGHT ON ROUND SHAPES. COSTS SOME SPEED.", true},
    VideoOption{"dolphin_disable_copy_filter", "NO BLUR FILTER",
                "LEAVES OUT THE CONSOLE'S BLUR AGAINST TV FLICKER.", true},
    VideoOption{"dolphin_force_true_color", "TRUE COLOR",
                "24-BIT COLOR: LESS BANDING IN SKIES AND SHADOWS.", true},
    VideoOption{"dolphin_mipmap_detection", "MIPMAP DETECTION",
                "KEEPS EFFECTS MADE WITH DISTANT TEXTURES RIGHT AT HIGH RESOLUTIONS.", true},
    VideoOption{"dolphin_efb_scaled_copy", "SCALED EFFECTS",
                "DRAWS REFLECTIONS AND BLUR EFFECTS AT THE HIGHER RESOLUTION TOO."},
    VideoOption{"dolphin_disable_fog", "NO FOG", "CLEARER DISTANCE, BUT NOT AS THE GAME MEANT IT.",
                true},
    VideoOption{"dolphin_load_custom_textures", "TEXTURE PACKS",
                "USES HIGH RESOLUTION TEXTURES FROM DOLPHIN'S LOAD/TEXTURES FOLDER.", true},
    VideoOption{"dolphin_cache_custom_textures", "PRELOAD PACKS",
                "READS TEXTURE PACKS WHEN THE GAME STARTS. NEEDS A LOT OF MEMORY.", true},
    VideoOption{"dolphin_aspect_ratio", "ASPECT RATIO",
                "THE SHAPE OF THE PICTURE. AUTO FOLLOWS THE GAME."},
    VideoOption{"dolphin_widescreen_hack", "WIDESCREEN HACK",
                "SHOWS MORE AT THE SIDES IN 4:3 GAMES. THINGS MAY POP IN THERE."},
    VideoOption{"dolphin_shader_compilation_mode", "SHADERS",
                "HOW NEW EFFECTS ARE PREPARED. ON A MAC, ASYNC WORKS ONLY WITH VULKAN.", true},
    VideoOption{"dolphin_wait_for_shaders", "SHADERS AT START",
                "PREPARES KNOWN EFFECTS FIRST: A LONGER START, FEWER STUTTERS.", true},
    VideoOption{"dolphin_efb_access_enable", "EFB ACCESS",
                "LETS THE GAME READ ITS PICTURE, FOR SOME GLOW AND HEAT EFFECTS. SLOWER."},
    VideoOption{"dolphin_efb_to_texture", "EFB COPY ON GPU",
                "FASTER. TURN OFF IF VISORS OR SCREENS IN THE GAME LOOK WRONG."},
    VideoOption{"dolphin_texture_cache_accuracy", "TEXTURE ACCURACY",
                "SAFE FIXES WRONG OR MISSING TEXT AND TEXTURES. FAST IS FASTEST."},
    VideoOption{"dolphin_gpu_texture_decoding", "GPU TEXTURES",
                "UNPACKS TEXTURES ON THE GRAPHICS CARD. HELPS WHEN THE CPU IS BUSY.", true},
    VideoOption{"dolphin_vertex_rounding", "VERTEX ROUNDING",
                "FIXES GAPS IN 2D PARTS OF SOME GAMES AT HIGH RESOLUTIONS."},
};

using Value = std::pair<std::string_view, std::string_view>;

// All presets set the same options, so that going from one to another leaves nothing behind. They
// all use Vulkan, the default; the renderer is left alone where there is no choice. On a Mac,
// Dolphin prepares shaders in the background only with Vulkan. None uses anti-aliasing: with
// ubershaders on Vulkan, the first frame then takes most of a minute (measured on an M1 Max).
constexpr std::array kDefault{
    Value{kRendererOption, "vulkan"},
    Value{"dolphin_efb_scale", "1"},
    Value{"dolphin_anti_aliasing", "0"},
    Value{"dolphin_max_anisotropy", "0"},
    Value{"dolphin_pixel_lighting", "disabled"},
    Value{"dolphin_disable_copy_filter", "enabled"},
    Value{"dolphin_force_true_color", "enabled"},
    Value{"dolphin_mipmap_detection", "disabled"},
    Value{"dolphin_shader_compilation_mode", "0"},
    Value{"dolphin_efb_access_enable", "disabled"},
};
constexpr std::array kFast{
    Value{kRendererOption, "vulkan"},
    Value{"dolphin_efb_scale", "2"},
    Value{"dolphin_anti_aliasing", "0"},
    Value{"dolphin_max_anisotropy", "2"},
    Value{"dolphin_pixel_lighting", "disabled"},
    Value{"dolphin_disable_copy_filter", "enabled"},
    Value{"dolphin_force_true_color", "enabled"},
    Value{"dolphin_mipmap_detection", "disabled"},
    Value{"dolphin_shader_compilation_mode", "2"},
    Value{"dolphin_efb_access_enable", "disabled"},
};
constexpr std::array kBalanced{
    Value{kRendererOption, "vulkan"},
    Value{"dolphin_efb_scale", "4"},
    Value{"dolphin_anti_aliasing", "0"},
    Value{"dolphin_max_anisotropy", "4"},
    Value{"dolphin_pixel_lighting", "enabled"},
    Value{"dolphin_disable_copy_filter", "enabled"},
    Value{"dolphin_force_true_color", "enabled"},
    Value{"dolphin_mipmap_detection", "enabled"},
    Value{"dolphin_shader_compilation_mode", "2"},
    Value{"dolphin_efb_access_enable", "enabled"},
};
constexpr std::array kBest{
    Value{kRendererOption, "vulkan"},
    Value{"dolphin_efb_scale", "6"},
    Value{"dolphin_anti_aliasing", "0"},
    Value{"dolphin_max_anisotropy", "4"},
    Value{"dolphin_pixel_lighting", "enabled"},
    Value{"dolphin_disable_copy_filter", "enabled"},
    Value{"dolphin_force_true_color", "enabled"},
    Value{"dolphin_mipmap_detection", "enabled"},
    Value{"dolphin_shader_compilation_mode", "2"},
    Value{"dolphin_efb_access_enable", "enabled"},
};

constexpr std::array kPresets{
    VideoPreset{"DEFAULT", "AS DOLPHIN COMES: THE CONSOLE'S OWN RESOLUTION.", kDefault},
    VideoPreset{"FAST", "2X RESOLUTION. FOR WHEN A GAME RUNS TOO SLOWLY.", kFast},
    VideoPreset{"BALANCED", "4X RESOLUTION, SHARP TEXTURES AND ALL OF THE GAME'S EFFECTS.",
                kBalanced},
    VideoPreset{"BEST", "6X RESOLUTION (4K), SCALED DOWN FOR SMOOTH EDGES. NEEDS A FAST COMPUTER.",
                kBest},
};

} // namespace

std::span<const VideoOption> videoOptions() { return kOptions; }

bool needsReload(const CoreOptions& options, const CoreOptions::Option& option) {
    if (option.key == "dolphin_efb_scale" || option.key == "dolphin_aspect_ratio") {
        const auto* renderer = options.find(kRendererOption);
        return renderer && renderer->loadedValue == "vulkan";
    }
    if (const auto it = std::ranges::find(kOptions, option.key, &VideoOption::key);
        it != kOptions.end() && it->reload) {
        return true;
    }
    std::string info = option.description + ' ' + option.info;
    for (char& c : info) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return info.find("restart") != std::string::npos;
}

bool waitsForReload(const CoreOptions& options, const CoreOptions::Option& option) {
    return option.value != option.loadedValue && needsReload(options, option);
}

std::string videoValue(const CoreOptions::Option& option) {
    if (option.value == "enabled") return "ON";
    if (option.value == "disabled") return "OFF";
    const std::string_view label = option.label(option.value);
    if (label == "Async (Skip Rendering)") return "Async (Skip)";
    // "4x Native (2560x2112) for 1440p" -> "4x 2560x2112"
    if (option.key == "dolphin_efb_scale") {
        const auto open = label.find('(');
        const auto close = label.find(')', open);
        if (open != std::string_view::npos && close != std::string_view::npos) {
            return option.value + "x " + std::string(label.substr(open + 1, close - open - 1));
        }
    }
    return std::string(label);
}

std::span<const VideoPreset> videoPresets() { return kPresets; }

int currentPreset(const CoreOptions& options) {
    const auto set = [&](const Value& v) {
        const auto* o = options.find(v.first);
        return !o || o->value == v.second;
    };
    const auto it = std::ranges::find_if(
        kPresets, [&](const VideoPreset& p) { return std::ranges::all_of(p.values, set); });
    return it == kPresets.end() ? -1 : static_cast<int>(it - kPresets.begin());
}

} // namespace retroz::systems
