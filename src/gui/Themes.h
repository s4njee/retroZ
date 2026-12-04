// The GUI's themes, by the setting that picks them (docs/themes-plan.md).
#pragma once

#include "config/Settings.h"
#include "gui/Canvas.h"
#include "gui/Theme.h"

#include <memory>
#include <string_view>

namespace retroz::gui {

// Whether this build has the theme. Win32 Classic comes with E11.5.
bool themeAvailable(config::GuiTheme theme);

// The theme's name in GUI OPTIONS and messages.
std::string_view themeLabel(config::GuiTheme theme);

// The theme the GUI draws with when `wanted` is chosen: `wanted` if this build has it, else
// ZSNES's.
config::GuiTheme effectiveTheme(config::GuiTheme wanted);

// Whether Blackbird draws dark: its mode, or with `system` the OS's appearance.
bool blackbirdDark(config::ThemeMode mode, bool systemDark);

// The theme the GUI settings pick. The ZSNES theme draws into `canvas`; `systemDark` is
// whether the OS uses a dark appearance.
std::unique_ptr<Theme> makeTheme(const config::Settings::Gui& gui, Canvas& canvas, bool systemDark);

} // namespace retroz::gui
