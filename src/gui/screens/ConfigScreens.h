// OPTIONS (4), SOUND CONFIG (6), MISC KEYS (9), SETUP PATHS (19), SAVE OPTIONS (20), SPEED
// OPTIONS (21), VIDEO CONFIG (5) and retroZ's CORE OPTIONS.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only (see
// assets/zsnes/PROVENANCE.md).
#pragma once

#include "config/Settings.h"
#include "gui/Screen.h"
#include "gui/screens/FileList.h"

#include <string>

namespace retroz::gui {

class OptionsScreen final : public Screen {
public:
    OptionsScreen() : Screen(WindowId::Options) {}
    std::string_view title() const override { return "OPTIONS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

class SoundScreen final : public Screen {
public:
    SoundScreen() : Screen(WindowId::Sound) {}
    std::string_view title() const override { return "SOUND CONFIG"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

// Asks for a binding for `hotkey` (DGOptnsProcBox).
void promptHotkey(Gui& gui, config::Hotkey hotkey);

class MiscKeysScreen final : public Screen {
public:
    MiscKeysScreen() : Screen(WindowId::GameKeys) {}
    std::string_view title() const override { return "MISC KEYS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
};

class PathsScreen final : public Screen {
public:
    PathsScreen() : Screen(WindowId::Paths) {}
    std::string_view title() const override { return "SETUP PATHS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    void tick(Gui&) override;
    bool wantsEscape() const override { return false; }
    int editing() const { return editing_; }

private:
    int editing_ = -1; // GUIInputBox - 1
    unsigned blink_ = 0;
};

class SavesScreen final : public Screen {
public:
    SavesScreen() : Screen(WindowId::Saves) {}
    std::string_view title() const override { return "SAVE OPTIONS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

class SpeedScreen final : public Screen {
public:
    SpeedScreen() : Screen(WindowId::Speed) {}
    std::string_view title() const override { return "SPEED OPTIONS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
};

class VideoScreen final : public Screen {
public:
    VideoScreen() : Screen(WindowId::Video) {}
    std::string_view title() const override { return "VIDEO CONFIG"; }
    void opened(Gui& gui) override;
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void drag(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    int tab() const { return tab_; }
    int cursor() const { return cursor_; }

private:
    void draw3d(Gui& gui, Painter& p);
    void step3d(Gui& gui, int direction);
    void click3d(Gui& gui, int x, int y);
    void key3d(Gui& gui, GuiKey key);
    void drawResolution(Gui& gui, Painter& p);
    void clickResolution(Gui& gui, int x, int y);
    void stepResolution(Gui& gui, int direction);
    void drawShader(Gui& gui, Painter& p);
    void shaderButton(Gui& gui, int button);
    void clickShader(Gui& gui, int x, int y);
    void keyShader(Gui& gui, GuiKey key, char upper);
    void listShaders(Gui& gui, std::filesystem::path dir);
    void chooseShader(Gui& gui);
    void stepShader(Gui& gui, int delta);
    void adjustShader(Gui& gui, int direction);
    bool wantsEscape() const override { return tab_ == 3 && browseShaders_; }

    DirListing shaderList_;
    int shaderCursor_ = 0;
    int shaderView_ = 0;
    int paramCursor_ = 0;
    int paramView_ = 0;
    bool browseShaders_ = false;

    int tab_ = 0;      // MODES, FILTERS, 3D and SHADER
    int resView_ = 0;  // the 3D tab's first visible choice
    int cursor3d_ = 0; // the same tab's list of settings, for a core with many
    int view3d_ = 0;
    int cursor_ = 0; // GUIcurrentvideocursloc
    int view_ = 0;   // GUIcurrentvideoviewloc
};

class CoreOptionsScreen final : public Screen {
public:
    CoreOptionsScreen() : Screen(WindowId::CoreOptions) {}
    std::string_view title() const override { return "CORE OPTIONS"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void drag(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    int cursor() const { return cursor_; }

private:
    void step(Gui& gui, int direction) const;
    int cursor_ = 0;
    int view_ = 0;
};

} // namespace retroz::gui
