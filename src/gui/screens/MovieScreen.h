// Based on ZSNES 1.51's DisplayGUIMovies, DisplayGUIMovieClick and GUIMovieKeys.
// Copyright (C) 1997-2007 ZSNES Team; C++ port for retroZ. GPL-2.0-only.
#pragma once

#include "emu/Movie.h"
#include "gui/Screen.h"

namespace retroz::gui {

class MovieScreen final : public Screen {
public:
    MovieScreen() : Screen(WindowId::Movie) {}
    std::string_view title() const override { return "MOVIE OPTIONS"; }
    void opened(Gui&) override { confirmOverwrite_ = false; }
    void draw(Gui&, Painter&) override;
    void click(Gui&, int, int) override;
    void buttonReleased(Gui&, int) override;
    void key(Gui&, GuiKey, char, char) override;
    bool wantsEscape() const override { return confirmOverwrite_; }

private:
    emu::MovieStart start_ = emu::MovieStart::Now;
    int slot_ = 0;
    int tab_ = 0;
    bool counter_ = false;
    bool confirmOverwrite_ = false;
    bool dumpMovie_ = false;
    bool includeEffects_ = false;
};

} // namespace retroz::gui
