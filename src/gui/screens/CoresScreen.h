#pragma once

#include "gui/Screen.h"

#include <string>
#include <vector>

namespace retroz::gui {

class CoresScreen final : public Screen {
public:
    CoresScreen() : Screen(WindowId::Cores) {}
    std::string_view title() const override { return "CORES"; }
    void opened(Gui& gui) override;
    void draw(Gui& gui, Painter& p) override;
    void key(Gui& gui, GuiKey key, char character, char upper) override;
    void click(Gui& gui, int x, int y) override;

private:
    void select(Gui& gui, int index);
    void action(Gui& gui, bool confirmed);

    int selected_ = 0;
    int first_ = 0;
    int licenseTop_ = 0;
    std::string name_;
    std::string found_, version_, license_;
    bool installed_ = false;
    std::string status_;
    std::vector<std::string> licenseLines_;
};

} // namespace retroz::gui
