#include "gui/Themes.h"

#include "gui/ZsnesTheme.h"
#include "gui/themes/BlackbirdTheme.h"

namespace retroz::gui {

bool themeAvailable(config::GuiTheme theme) { return theme != config::GuiTheme::Win32; }

std::string_view themeLabel(config::GuiTheme theme) {
    switch (theme) {
    case config::GuiTheme::Zsnes: return "ZSNES";
    case config::GuiTheme::Blackbird: return "BLACKBIRD";
    case config::GuiTheme::Win32: return "WIN32";
    }
    return {};
}

config::GuiTheme effectiveTheme(config::GuiTheme wanted) {
    return themeAvailable(wanted) ? wanted : config::GuiTheme::Zsnes;
}

bool blackbirdDark(config::ThemeMode mode, bool systemDark) {
    switch (mode) {
    case config::ThemeMode::Dark: return true;
    case config::ThemeMode::Light: return false;
    case config::ThemeMode::System: return systemDark;
    }
    return true;
}

std::unique_ptr<Theme> makeTheme(const config::Settings::Gui& gui, Canvas& canvas,
                                 bool systemDark) {
    switch (effectiveTheme(gui.theme)) {
    case config::GuiTheme::Blackbird:
        return std::make_unique<BlackbirdTheme>(blackbirdDark(gui.blackbirdMode, systemDark),
                                                gui.blackbirdAccent);
    case config::GuiTheme::Zsnes:
    case config::GuiTheme::Win32: break;
    }
    return std::make_unique<ZsnesTheme>(canvas);
}

} // namespace retroz::gui
