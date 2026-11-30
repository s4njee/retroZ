// A GuiHost that records what the GUI asked for, and a GUI wired to it.
#pragma once

#include "config/Settings.h"
#include "gui/Gui.h"
#include "libretro/CoreOptions.h"

#include <filesystem>
#include <string>
#include <vector>

namespace retroz::test {

struct FakeHost final : gui::GuiHost {
    int resumes = 0, quits = 0, resets = 0, fullscreens = 0, minimizes = 0, configSaves = 0,
        settingsChanges = 0;
    bool loadResult = true;
    std::vector<std::filesystem::path> loads;
    std::vector<std::string> urls;
    void resumeGame() override { ++resumes; }
    void quit() override { ++quits; }
    void resetGame() override { ++resets; }
    void toggleFullscreen() override { ++fullscreens; }
    void minimize() override { ++minimizes; }
    bool loadGame(const std::filesystem::path& path) override {
        loads.push_back(path);
        return loadResult;
    }
    void saveConfig() override { ++configSaves; }
    void settingsChanged() override { ++settingsChanges; }
    void openUrl(std::string_view url) override { urls.emplace_back(url); }
    // Tests see no drives or volumes, so listings are the same on every OS.
    std::vector<platform::VolumeRoot> volumeRoots() override { return {}; }

    CoreOptions* options = nullptr;
    std::string core;
    std::vector<std::pair<std::string, std::string>> coreOptionChanges;
    CoreOptions* coreOptions() override { return options; }
    std::string coreName() override { return core; }
    void setCoreOption(const std::string& key, const std::string& value) override {
        coreOptionChanges.emplace_back(key, value);
        if (options) options->set(key, value);
    }
};

// Settings are constructed before the GUI that refers to them.
struct GuiHarness {
    FakeHost host;
    config::Settings settings;
    gui::Gui g;
    explicit GuiHarness(gui::WindowButtons buttons = gui::WindowButtons::Sdl,
                        const config::Settings& initial = {})
        : settings(initial), g(host, settings, buttons) {}
};

} // namespace retroz::test
