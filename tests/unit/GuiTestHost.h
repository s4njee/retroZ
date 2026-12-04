// A GuiHost that records what the GUI asked for, and a GUI wired to it.
#pragma once

#include "config/Settings.h"
#include "gui/Gui.h"
#include "libretro/CoreOptions.h"

#include <filesystem>
#include <map>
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
    bool dark = true; // the OS's appearance
    bool systemDarkMode() override { return dark; }
    // Tests see no drives or volumes, so listings are the same on every OS.
    std::vector<platform::VolumeRoot> volumeRoots() override { return {}; }

    CoreOptions* options = nullptr;
    std::string core;
    std::map<std::pair<unsigned, unsigned>, std::string> inputLabels;
    std::vector<std::pair<std::string, std::string>> coreOptionChanges;
    CoreOptions* coreOptions() override { return options; }
    std::string coreName() override { return core; }
    std::string_view inputLabel(unsigned port, unsigned button) override {
        const auto label = inputLabels.find({port, button});
        return label != inputLabels.end() ? std::string_view(label->second) : std::string_view{};
    }
    void setCoreOption(const std::string& key, const std::string& value) override {
        coreOptionChanges.emplace_back(key, value);
        if (options) options->set(key, value);
    }

    std::vector<emu::Cheat> cheatList;
    emu::CheatSearch search;
    std::vector<std::uint8_t> ram;
    std::optional<retroz::systems::SystemId> ramSystem = retroz::systems::SystemId::SNES;
    std::uint32_t ramAddress = 0x7E0000;
    int cheatChanges = 0, cheatSaves = 0, cheatLoads = 0;
    std::vector<emu::Cheat>* cheats() override { return &cheatList; }
    void cheatsChanged() override { ++cheatChanges; }
    bool saveCheatFile() override { return ++cheatSaves, true; }
    bool loadCheatFile() override { return ++cheatLoads, true; }
    emu::CheatSearch* cheatSearch() override { return &search; }
    emu::CheatMemory cheatMemory() override {
        if (ram.empty()) return emu::CheatMemory(ramSystem, {});
        return emu::CheatMemory(ramSystem, {{ramAddress, ram}});
    }

    std::vector<std::string> discs;
    unsigned disc = 0;
    bool tray = false;
    unsigned discCount() override { return static_cast<unsigned>(discs.size()); }
    unsigned discIndex() override { return disc; }
    bool trayOpen() override { return tray; }
    void setTrayOpen(bool open) override { tray = open; }
    void insertDisc(unsigned index) override { disc = index; }
    std::string discLabel(unsigned index) override { return discs.at(index); }

    int slot = 0, stateSaves = 0, stateLoads = 0;
    int stateSlot() override { return slot; }
    void setStateSlot(int s) override { slot = s; }
    void saveState() override { ++stateSaves; }
    void loadState() override { ++stateLoads; }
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
