// retroZ's DEVICES window. ZSNES 1.51's CONFIG > DEVICES chose the SNES's mouse, Super Scope and
// multitap; retroZ asks the core what each port can have instead, in the INPUT window's style
// (player tabs, radio buttons).
#include "gui/screens/DevicesScreen.h"

#include "config/Settings.h"
#include "gui/Gui.h"
#include "gui/Utf8.h"
#include "gui/screens/Screens.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <span>
#include <string>
#include <string_view>

namespace retroz::gui {
namespace {

using widgets::inArea;

constexpr std::array<std::string_view, config::kPlayers> kTabs{"#1", "#2", "#3", "#4", "#5"};
constexpr int kFirstRow = 36;
constexpr int kRowHeight = 10;
constexpr unsigned kDeviceRows = 12;   // Dolphin's Wii ports list eleven devices and None
constexpr std::size_t kNameChars = 38; // from x 20 to the window's right edge

unsigned portCount(Gui& gui) {
    return std::min(gui.host().devicePorts(), static_cast<unsigned>(kTabs.size()));
}

// Whether the core lists devices for any port; most list none and get the RetroPad.
bool hasChoices(Gui& gui) {
    for (unsigned port = 0; port < portCount(gui); ++port) {
        if (!gui.host().deviceChoices(port).empty()) return true;
    }
    return false;
}

} // namespace

void DevicesScreen::draw(Gui& gui, Painter& p) {
    auto& host = gui.host();
    if (!hasChoices(gui)) {
        p.textYellow(6, 16, "DEVICES:");
        p.text(6, 30,
               gui.gameLoaded() ? GuiText("THIS GAME'S CORE HAS NO OTHER DEVICES.")
                                : GuiText("LOAD A GAME TO CHOOSE ITS DEVICES."));
        return;
    }
    const unsigned ports = portCount(gui);
    tab_ = std::clamp(tab_, 0, static_cast<int>(ports) - 1);
    p.tabs(std::span(kTabs).first(ports), tab_);
    p.textYellow(6, 26, "DEVICE:");

    const auto port = static_cast<unsigned>(tab_);
    const auto choices = host.deviceChoices(port);
    if (choices.empty()) {
        p.text(6, kFirstRow + 2, "THE CORE LISTS NO DEVICES FOR THIS PORT.");
    }
    const unsigned current = host.portDevice(port);
    for (std::size_t i = 0; i < choices.size() && i < kDeviceRows; ++i) {
        // The core's name is data; ZSNES's font has no lower case.
        std::string name = choices[i].name;
        for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        p.radio(5, kFirstRow + kRowHeight * static_cast<int>(i), choices[i].id == current,
                utf8FitWords(name, kNameChars));
    }
    p.text(6, 164, "A CHOICE APPLIES AT ONCE, AND IS SAVED");
    p.text(6, 172,
           gui.settings().input.gameSpecific ? GuiText("WITH THIS GAME'S INPUT SETTINGS.")
                                             : GuiText("WITH THE SYSTEM'S INPUT SETTINGS."));
}

void DevicesScreen::choose(Gui& gui, unsigned index) const {
    const auto port = static_cast<unsigned>(tab_);
    const auto choices = gui.host().deviceChoices(port);
    if (index >= choices.size() || index >= kDeviceRows) return;
    gui.settings().input.players[port].coreDevice = static_cast<int>(choices[index].id);
    gui.host().settingsChanged();
}

void DevicesScreen::click(Gui& gui, int x, int y) {
    if (!hasChoices(gui)) return;
    const auto ports = static_cast<int>(portCount(gui));
    // The port tabs (GUIPTabClick, as in INPUT).
    for (int t = 0; t < ports; ++t) {
        if (inArea(x, y, t * 22 + 1, 11, t * 22 + 20, 22)) tab_ = t;
    }
    // A row: its radio button or its name.
    if (inArea(x, y, 6, kFirstRow + 1, 247,
               kFirstRow + kRowHeight * static_cast<int>(kDeviceRows) - 3)) {
        const int row = (y - kFirstRow - 1) / kRowHeight;
        if ((y - kFirstRow - 1) % kRowHeight <= 6) choose(gui, static_cast<unsigned>(row));
    }
}

void DevicesScreen::key(Gui& gui, GuiKey key, char, char) {
    if (!hasChoices(gui)) return;
    const auto port = static_cast<unsigned>(tab_);
    if (key == GuiKey::Tab) {
        tab_ = (tab_ + 1) % static_cast<int>(portCount(gui));
        return;
    }
    if (key != GuiKey::Up && key != GuiKey::Down) return;
    // Up and Down choose the device above or below the current one.
    const auto choices = gui.host().deviceChoices(port);
    const unsigned current = gui.host().portDevice(port);
    const auto found = std::ranges::find_if(
        choices, [current](const emu::ControllerType& t) { return t.id == current; });
    const auto count = static_cast<int>(std::min<std::size_t>(choices.size(), kDeviceRows));
    if (count == 0) return;
    int index = found == choices.end() ? 0 : static_cast<int>(found - choices.begin());
    index = std::clamp(index + (key == GuiKey::Down ? 1 : -1), 0, count - 1);
    choose(gui, static_cast<unsigned>(index));
}

} // namespace retroz::gui
