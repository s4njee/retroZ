// RESET GAME (12), ABOUT (11) and GUI OPTIONS (10): DisplayGUIReset, DisplayGUIAbout and
// DisplayGUIOptns with their click and key handlers.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/SimpleScreens.h"

#include "app/Version.h"
#include "gui/Gui.h"
#include "gui/Themes.h"
#include "gui/screens/Screens.h"
#include "platform/Platform.h"

#include <algorithm>
#include <cctype>
#include <format>

namespace retroz::gui {
namespace {

using widgets::hitsCheckbox;
using widgets::hitsRadio;
using widgets::inArea;

std::string clip(std::string_view s, std::size_t n) { return std::string(s.substr(0, n)); }

} // namespace

// --- RESET GAME -------------------------------------------------------------------------------

void ResetScreen::draw(Gui& gui, Painter& p) {
    // The red box marks the keyboard choice.
    if (choice_ != 0) {
        p.marker(79, 29, 118, 42);
    } else {
        p.marker(19, 29, 58, 42);
    }
    const auto base = ButtonTone::Dialog;
    p.button(20, 30, 56, 41, "YES", gui.pressedButton() == 2, base);
    p.button(80, 30, 116, 41, "NO", gui.pressedButton() == 3, base);
    p.textYellow(6, 16, "RESET: ARE YOU SURE ?");
}

void ResetScreen::click(Gui& gui, int x, int y) {
    // DisplayGUIResetClick: GUIPHoldbutton for YES (2) and NO (3).
    if (inArea(x, y, 20, 30, 56, 41)) gui.holdButton(20, 30, 56, 41, 2);
    if (inArea(x, y, 80, 30, 116, 41)) gui.holdButton(80, 30, 116, 41, 3);
}

void ResetScreen::buttonReleased(Gui& gui, int button) {
    // GUIProcReset.
    gui.closeWindow(id());
    if (button == 2) gui.host().resetGame();
}

void ResetScreen::key(Gui& gui, GuiKey key, char, char upper) {
    // GUIResetKeys.
    if (key == GuiKey::Left) choice_ = 0;
    if (key == GuiKey::Right) choice_ = 1;
    bool yes = upper == 'Y';
    bool no = upper == 'N';
    if (key == GuiKey::Enter) (choice_ == 0 ? yes : no) = true;
    if (yes) {
        gui.closeWindow(id());
        gui.host().resetGame();
    } else if (no) {
        gui.closeWindow(id(), true); // the keyboard path reopens the menu; the mouse doesn't
    }
}

// --- ABOUT ------------------------------------------------------------------------------------

namespace {

std::string_view osVersionText() {
    switch (platform::currentOs()) {
    case platform::Os::Windows: return "WIN VERSION";
    case platform::Os::MacOS: return "MAC VERSION";
    case platform::Os::Linux: break;
    }
    return "LINUX VERSION";
}

} // namespace

void AboutScreen::draw(Gui& gui, Painter& p) {
    if (easterEgg_) {
        p.text(42, 36, "HIDDEN MESSAGE!");
        p.text(30, 96, "PRESS 'E' TO RETURN ");
        p.text(39, 106, "TO THE ABOUT BOX");
        return;
    }
    const GameInfo& info = gui.gameInfo();
    p.text(6, 16, std::format("RETROZ V{}", kVersion));
    p.text(6, 26, osVersionText());
    p.textYellow(6, 36, "ZSNES TEAM:");
    p.text(6, 46, "    ZSKNIGHT      _DEMO_");
    p.text(6, 56, "    PAGEFAULT     NACH");
    p.textYellow(6, 66, "CORE:");
    if (info.coreName.empty()) {
        p.text(6, 76, "    NO GAME LOADED");
    } else {
        p.text(6, 76, "    " + clip(info.coreName, 26));
        p.text(6, 86, "    " + clip(info.coreVersion, 26));
        p.text(6, 96,
               "    " + clip(info.coreLicense.empty() ? "LICENSE UNKNOWN" : info.coreLicense, 26));
        p.text(6, 106, "    " + clip(info.systemName, 26));
    }
    p.text(6, 116, "LIBRETRO API: LIBRETRO TEAM");
    p.text(6, 131, "retroZ comes with ABSOLUTELY");
    p.text(6, 141, "NO WARRANTY.  This is free");
    p.text(6, 151, "software, and you are welcome");
    p.text(6, 161, "to redistribute it under");
    p.text(6, 171, "certain conditions; please");
    p.text(6, 181, "read 'LICENSE' (GPL v2)");
    p.text(6, 191, "thoroughly before doing so.");

    const auto base = ButtonTone::Standard;
    p.button(90, 22, 175, 32, "PROJECT PAGE", gui.pressedButton() == 65, base);
    p.button(90, 33, 175, 43, "DOCUMENTATION", gui.pressedButton() == 66, base);
}

void AboutScreen::click(Gui& gui, int x, int y) {
    if (easterEgg_) return;
    if (inArea(x, y, 90, 22, 175, 32)) gui.holdButton(90, 22, 175, 32, 65);
    if (inArea(x, y, 90, 33, 175, 43)) gui.holdButton(90, 33, 175, 43, 66);
}

void AboutScreen::buttonReleased(Gui& gui, int button) {
    if (button == 65) gui.host().openUrl("https://github.com/s4njee/retroZ");
    if (button == 66) gui.host().openUrl("https://github.com/s4njee/retroZ#readme");
}

void AboutScreen::key(Gui&, GuiKey, char, char upper) {
    if (upper == 'E') easterEgg_ = !easterEgg_;
}

// --- GUI OPTIONS ------------------------------------------------------------------------------

namespace {

// CurPalSelect: which color the R/G/B sliders edit.
std::array<std::uint8_t*, 3> paletteChannels(config::GuiColors& c, int which) {
    if (which == 1) return {&c.titleR, &c.titleG, &c.titleB};
    if (which == 2) return {&c.windowR, &c.windowG, &c.windowB};
    return {&c.backgroundR, &c.backgroundG, &c.backgroundB};
}

struct EffectButton {
    int x, y;
    config::GuiEffect effect;
    std::string_view label;
    int underline;
};
// The THEME choice (a retroZ addition): its radio button and shortcut letter.
struct ThemeButton {
    int x;
    config::GuiTheme theme;
    int underline;
    char key;
};
constexpr int kThemeY = 160;
constexpr std::array<ThemeButton, 3> kThemes{{
    {48, config::GuiTheme::Zsnes, 0, 'Z'},
    {98, config::GuiTheme::Blackbird, 1, 'L'},
    {176, config::GuiTheme::Win32, 1, 'I'},
}};

// Chooses a theme, if this build has it.
void chooseTheme(Gui& gui, config::GuiTheme theme) {
    if (!themeAvailable(theme)) {
        gui.showMessage(GuiText::label(std::format("{} ISN'T AVAILABLE YET.", themeLabel(theme))));
        return;
    }
    if (gui.settings().gui.theme == theme) return;
    gui.settings().gui.theme = theme;
    gui.themeChanged();
}

// Blackbird's options, in place of the color sliders while it's the theme (retroZ additions).
struct ModeButton {
    int x;
    config::ThemeMode mode;
    std::string_view label;
};
constexpr int kModeY = 108;
constexpr std::array<ModeButton, 3> kModes{{
    {48, config::ThemeMode::Dark, "DARK"},
    {98, config::ThemeMode::Light, "LIGHT"},
    {148, config::ThemeMode::System, "SYSTEM"},
}};
struct AccentButton {
    int x;
    config::ThemeAccent accent;
    std::string_view label;
};
constexpr int kAccentY = 122;
constexpr std::array<AccentButton, 4> kAccents{{
    {48, config::ThemeAccent::Amber, "AMBER"},
    {98, config::ThemeAccent::Red, "RED"},
    {140, config::ThemeAccent::Blue, "BLUE"},
    {182, config::ThemeAccent::Green, "GREEN"},
}};

bool blackbirdShown(const config::Settings::Gui& g) {
    return effectiveTheme(g.theme) == config::GuiTheme::Blackbird;
}

constexpr std::array<EffectButton, 6> kEffects{{
    {72, 88, config::GuiEffect::None, "NONE", 3},
    {122, 88, config::GuiEffect::Snow, "SNOW", 1},
    {182, 88, config::GuiEffect::Burn, "BURNING", 2},
    {72, 98, config::GuiEffect::Smoke, "SMOKE", 3},
    {122, 98, config::GuiEffect::WaterA, "WATER A", 6},
    {182, 98, config::GuiEffect::WaterB, "WATER B", 6},
}};

} // namespace

void GuiOptionsScreen::draw(Gui& gui, Painter& p) {
    auto& g = gui.settings().gui;
    const bool blackbird = blackbirdShown(g);
    if (!blackbird) {
        const auto channels = paletteChannels(g.colors, palette_);
        for (int i = 0; i < 3; ++i) {
            const int value = *channels[static_cast<std::size_t>(i)];
            // GUICslidSet / GUICslidText: position value*4+2, the value right-aligned in 2.
            std::string text = widgets::number(value);
            if (text.size() < 2) text.insert(0, 2 - text.size(), ' ');
            p.slider(25, 127, 124 + 12 * i, value * 4 + 2, text);
        }
    }

    p.textYellow(6, 16, "GUI SWITCHES:");
    p.checkbox(12, 23, g.rightClickOpensGui, "RCLICK OPENS GUI", 1);
    p.checkbox(12, 33, g.swapMouseButtons, "SWAP L/R MBUTTONS", 6);
    p.checkbox(12, 43, g.mouseShadow, "SHOW MOUSE SHADOW", 0);
    // The pointer follows the OS cursor, which can't wrap around the window.
    p.checkbox(12, 53, g.mouseWrap, "MICE WRAP GUI WIN", 0, false);

    p.checkbox(129, 23, g.escToMenu, "ESC TO GAME MENU", 7);
    p.checkbox(129, 33, g.gamepadControlsGui, "CTRL GUI W/GPAD1", 6);
    p.checkbox(129, 43, g.filteredGui, "FILTERED GUI", 0);
    p.checkbox(129, 53, g.customFont, "USE CUSTOM FONT", 12, false);
    p.checkbox(129, 63, g.saveWindowPositions, "SAVE GUI WIN POS", 9);

    p.textYellow(6, 91, "BG EFFECTS:");
    for (const auto& e : kEffects)
        p.radio(e.x, e.y, g.effect == e.effect, GuiText::label(e.label), e.underline);

    if (blackbird) {
        // Blackbird's own colors replace ZSNES's palette.
        p.textYellow(6, kModeY + 3, "MODE:");
        for (const auto& m : kModes)
            p.radio(m.x, kModeY, g.blackbirdMode == m.mode, GuiText::label(m.label));
        p.textYellow(6, kAccentY + 3, "ACCENT:");
        for (const auto& a : kAccents)
            p.radio(a.x, kAccentY, g.blackbirdAccent == a.accent, GuiText::label(a.label));
    } else {
        p.textYellow(6, 111, "COLOR:");
        p.text(60, 111, "BACK");
        p.text(100, 111, "TITLE");
        p.text(145, 111, "WIN");
        p.text(16, 123, "R");
        p.text(16, 135, "G");
        p.text(16, 147, "B");
        p.radio(48, 108, palette_ == 0, "", -1);
        p.radio(88, 108, palette_ == 1, "", -1);
        p.radio(133, 108, palette_ == 2, "", -1);
    }

    p.textYellow(6, kThemeY + 3, "THEME:");
    const auto active = effectiveTheme(g.theme);
    for (const auto& t : kThemes) {
        p.radio(t.x, kThemeY, active == t.theme, GuiText::label(themeLabel(t.theme)), t.underline,
                themeAvailable(t.theme));
    }
}

void GuiOptionsScreen::click(Gui& gui, int x, int y) {
    auto& g = gui.settings().gui;
    if (hitsCheckbox(x, y, 12, 23)) g.rightClickOpensGui = !g.rightClickOpensGui;
    if (hitsCheckbox(x, y, 12, 33)) g.swapMouseButtons = !g.swapMouseButtons;
    if (hitsCheckbox(x, y, 12, 43)) g.mouseShadow = !g.mouseShadow;
    if (hitsCheckbox(x, y, 129, 23)) g.escToMenu = !g.escToMenu;
    if (hitsCheckbox(x, y, 129, 33)) g.gamepadControlsGui = !g.gamepadControlsGui;
    if (hitsCheckbox(x, y, 129, 43)) g.filteredGui = !g.filteredGui;
    if (hitsCheckbox(x, y, 129, 63)) g.saveWindowPositions = !g.saveWindowPositions;
    for (const auto& e : kEffects) {
        if (hitsRadio(x, y, e.x, e.y)) g.effect = e.effect;
    }
    const bool blackbird = blackbirdShown(g);
    if (blackbird) {
        for (const auto& m : kModes) {
            if (hitsRadio(x, y, m.x, kModeY) && g.blackbirdMode != m.mode) {
                g.blackbirdMode = m.mode;
                gui.themeChanged();
            }
        }
        for (const auto& a : kAccents) {
            if (hitsRadio(x, y, a.x, kAccentY) && g.blackbirdAccent != a.accent) {
                g.blackbirdAccent = a.accent;
                gui.themeChanged();
            }
        }
    } else {
        if (hitsRadio(x, y, 48, 108)) palette_ = 0;
        if (hitsRadio(x, y, 88, 108)) palette_ = 1;
        if (hitsRadio(x, y, 133, 108)) palette_ = 2;
    }
    for (const auto& t : kThemes) {
        if (hitsRadio(x, y, t.x, kThemeY)) chooseTheme(gui, t.theme);
    }

    // The sliders: x 25..152, rows 122..126, 134..138 and 146..150; 4 pixels per step.
    if (!blackbird && x >= 25 && x <= 25 + 127) {
        const auto value = static_cast<std::uint8_t>((x - 25) >> 2);
        const auto channels = paletteChannels(g.colors, palette_);
        for (int i = 0; i < 3; ++i) {
            const int row = 122 + 12 * i;
            if (y < row || y > row + 4) continue;
            if (*channels[static_cast<std::size_t>(i)] != value) {
                *channels[static_cast<std::size_t>(i)] = value;
                gui.paletteChanged();
            }
            gui.holdSlider(25, 25 + 127, row + 2);
        }
    }
    gui.host().settingsChanged();
}

void GuiOptionsScreen::key(Gui& gui, GuiKey, char, char upper) {
    // GUIGUIOptnsKeys.
    auto& g = gui.settings().gui;
    switch (upper) {
    case 'S': g.mouseShadow = !g.mouseShadow; break;
    case 'G': g.escToMenu = !g.escToMenu; break;
    case 'W': g.saveWindowPositions = !g.saveWindowPositions; break;
    case 'C': g.rightClickOpensGui = !g.rightClickOpensGui; break;
    case 'U': g.gamepadControlsGui = !g.gamepadControlsGui; break;
    case '/': g.swapMouseButtons = !g.swapMouseButtons; break;
    case 'F': g.filteredGui = !g.filteredGui; break;
    case 'E': g.effect = config::GuiEffect::None; break;
    case 'N': g.effect = config::GuiEffect::Snow; break;
    case 'A': g.effect = config::GuiEffect::WaterA; break;
    case 'B': g.effect = config::GuiEffect::WaterB; break;
    case 'R': g.effect = config::GuiEffect::Burn; break;
    case 'K': g.effect = config::GuiEffect::Smoke; break;
    case 'Z':
    case 'L':
    case 'I':
        for (const auto& t : kThemes) {
            if (t.key == upper) chooseTheme(gui, t.theme);
        }
        break;
    default: return;
    }
    gui.host().settingsChanged();
}

// --- BIOS (retroZ) -----------------------------------------------------------------------------

namespace {

constexpr int kBiosRows = 13;
constexpr int kBiosScrollX = 232;
constexpr int kBiosScrollY = 51;
constexpr int kBiosScrollHeight = 120;

std::string_view biosSystemLabel(systems::SystemId id) {
    using enum systems::SystemId;
    switch (id) {
    case PSX: return "PSX";
    case GBA: return "GBA";
    case NDS: return "NDS";
    case GameCube: return "GC";
    case Genesis: return "MD";
    case MasterSystem: return "SMS";
    case GameGear: return "GG";
    case SegaCD: return "SCD";
    case Saturn: return "SAT";
    case Dreamcast: return "DC";
    case PCECD: return "PCE";
    default: return {};
    }
}

} // namespace

void BiosScreen::opened(Gui& gui) {
    const auto dir = platform::pathFromUtf8(gui.settings().paths.bios);
    status_.clear();
    for (const auto& bios : systems::biosManifest())
        status_.push_back(systems::checkBios(dir, bios));
    first_ = 0;
}

void BiosScreen::scrollTo(int first) {
    first_ = std::clamp(first, 0, std::max(0, static_cast<int>(status_.size()) - kBiosRows));
}

void BiosScreen::showSystem(systems::SystemId system) {
    const auto manifest = systems::biosManifest();
    const auto row = std::ranges::find(manifest, system, &systems::BiosFile::system);
    if (row != manifest.end()) scrollTo(static_cast<int>(row - manifest.begin()));
}

void BiosScreen::click(Gui&, int x, int y) {
    if (!inArea(x, y, kBiosScrollX, kBiosScrollY, kBiosScrollX + 7,
                kBiosScrollY + kBiosScrollHeight - 1))
        return;
    if (y < kBiosScrollY + 8)
        scrollTo(first_ - 1);
    else if (y >= kBiosScrollY + kBiosScrollHeight - 8)
        scrollTo(first_ + 1);
    else {
        const int last = std::max(0, static_cast<int>(status_.size()) - kBiosRows);
        scrollTo((y - kBiosScrollY - 8) * last / (kBiosScrollHeight - 17));
    }
}

void BiosScreen::key(Gui&, GuiKey key, char, char) {
    switch (key) {
    case GuiKey::Up: scrollTo(first_ - 1); break;
    case GuiKey::Down: scrollTo(first_ + 1); break;
    case GuiKey::PageUp: scrollTo(first_ - kBiosRows); break;
    case GuiKey::PageDown: scrollTo(first_ + kBiosRows); break;
    case GuiKey::Home: scrollTo(0); break;
    case GuiKey::End: scrollTo(static_cast<int>(status_.size())); break;
    default: break;
    }
}

void BiosScreen::draw(Gui& gui, Painter& p) {
    p.textYellow(6, 16, "BIOS FOLDER:");
    p.sunkenBox(6, 26, 232, 33);
    p.fieldText(8, 28, gui.settings().paths.bios, 37, false);
    p.textYellow(6, 42, "SYS FILE          REGION    STATUS");
    const auto manifest = systems::biosManifest();
    p.scrollBar(kBiosScrollX, kBiosScrollY, first_, static_cast<int>(status_.size()), kBiosRows,
                kBiosScrollHeight);
    for (int row = 0; row < kBiosRows; ++row) {
        const auto i = static_cast<std::size_t>(first_ + row);
        if (i >= status_.size()) break;
        const auto& bios = manifest[i];
        const int y = 54 + 9 * row;
        p.text(11, y, GuiText::label(biosSystemLabel(bios.system)));
        // The GameCube's IPLs show from their GC folder (USA/IPL.BIN), which the line below
        // the list names.
        std::string file(bios.file);
        if (file.starts_with("dolphin-emu/sys/gc/")) file.erase(0, 19);
        for (char& c : file) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        p.text(35, y, file);
        p.text(119, y, bios.region);
        const auto status = GuiText::label(systems::biosStatusName(status_[i]));
        if (status_[i] == systems::BiosStatus::Found) {
            p.textGreen(179, y, status);
        } else if (status_[i] == systems::BiosStatus::BadHash) {
            p.textYellow(179, y, status);
        } else {
            p.textDisabled(179, y, status);
        }
    }
    p.text(6, 174, "GC FILES GO IN DOLPHIN-EMU/SYS/GC/.");
    p.text(6, 182, "CHANGE THE FOLDER IN CONFIG > PATHS.");
}

} // namespace retroz::gui
