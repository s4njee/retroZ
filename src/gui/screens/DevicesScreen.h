// retroZ's DEVICES window (CONFIG > DEVICES, ZSNES's window 17): which device the core is told
// each controller port has, from the ones it lists (RETRO_ENVIRONMENT_SET_CONTROLLER_INFO).
#pragma once

#include "gui/Screen.h"

namespace retroz::gui {

class DevicesScreen final : public Screen {
public:
    DevicesScreen() : Screen(WindowId::AddOns) {}
    std::string_view title() const override { return "DEVICES"; }
    void draw(Gui& gui, Painter& p) override;
    void click(Gui& gui, int x, int y) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;

    int port() const { return tab_; }

private:
    void choose(Gui& gui, unsigned index) const;

    int tab_ = 0;
};

} // namespace retroz::gui
