#pragma once

#include "gui/Screen.h"

#include <string>

namespace retroz::gui {

class NetplayScreen final : public Screen {
public:
    NetplayScreen() : Screen(WindowId::NetPlay) {}
    std::string_view title() const override { return "INTERNET"; }
    int width() const override { return 236; }
    int height() const override { return 92; }
    void draw(Gui& gui, Painter& painter) override;
    void click(Gui& gui, int x, int y) override;
    void buttonReleased(Gui& gui, int button) override;
    void key(Gui& gui, GuiKey key, char value, char) override;

private:
    std::string address_ = "127.0.0.1";
    unsigned delay_ = 2;
    bool editing_ = false;
};

} // namespace retroz::gui
