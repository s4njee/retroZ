// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#include "gui/screens/Screens.h"

#include "gui/screens/CheatScreens.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/CoresScreen.h"
#include "gui/screens/DevicesScreen.h"
#include "gui/screens/InputScreen.h"
#include "gui/screens/LoadScreen.h"
#include "gui/screens/MovieScreen.h"
#include "gui/screens/NetplayScreen.h"
#include "gui/screens/SimpleScreens.h"
#include "gui/screens/StateScreens.h"

namespace retroz::gui {

std::unique_ptr<Screen> createScreen(WindowId id) {
    switch (id) {
    case WindowId::Load: return std::make_unique<LoadScreen>();
    case WindowId::Reset: return std::make_unique<ResetScreen>();
    case WindowId::About: return std::make_unique<AboutScreen>();
    case WindowId::GuiOptions: return std::make_unique<GuiOptionsScreen>();
    case WindowId::Input: return std::make_unique<InputScreen>();
    case WindowId::AddOns: return std::make_unique<DevicesScreen>();
    case WindowId::Options: return std::make_unique<OptionsScreen>();
    case WindowId::Video: return std::make_unique<VideoScreen>();
    case WindowId::Sound: return std::make_unique<SoundScreen>();
    case WindowId::GameKeys: return std::make_unique<MiscKeysScreen>();
    case WindowId::NetPlay: return std::make_unique<NetplayScreen>();
    case WindowId::Movie: return std::make_unique<MovieScreen>();
    case WindowId::Paths: return std::make_unique<PathsScreen>();
    case WindowId::Saves: return std::make_unique<SavesScreen>();
    case WindowId::Speed: return std::make_unique<SpeedScreen>();
    case WindowId::CoreOptions: return std::make_unique<CoreOptionsScreen>();
    case WindowId::StateConfirm: return std::make_unique<StateConfirmScreen>();
    case WindowId::ChooseSave: return std::make_unique<StateSelectScreen>();
    case WindowId::Cheat: return std::make_unique<CheatScreen>();
    case WindowId::Bios: return std::make_unique<BiosScreen>();
    case WindowId::Cores: return std::make_unique<CoresScreen>();
    case WindowId::Disc: return std::make_unique<DiscScreen>();
    case WindowId::DiscSystem: return std::make_unique<DiscSystemScreen>();
    case WindowId::CheatSearch: return std::make_unique<CheatSearchScreen>();
    default: return nullptr;
    }
}

namespace widgets {

std::string number(int value) { return std::to_string(value); }

} // namespace widgets

} // namespace retroz::gui
