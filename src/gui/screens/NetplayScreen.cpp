#include "gui/screens/NetplayScreen.h"

#include "emu/Rollback.h"
#include "gui/Gui.h"
#include "gui/Painter.h"

#include <algorithm>
#include <cctype>

namespace retroz::gui {
namespace {

constexpr int kHost = 1, kJoin = 2, kStop = 3, kLess = 4, kMore = 5;

} // namespace

void NetplayScreen::draw(Gui& gui, Painter& p) {
    const bool active = gui.host().netplayActive();
    p.text(6, 17, "PEER ADDRESS[:PORT]");
    p.sunkenBox(6, 25, 229, 38);
    const std::string_view value(address_);
    p.fieldText(8, 32, value.substr(value.size() > 36 ? value.size() - 36 : 0), 36, editing_);
    p.text(6, 48, "INPUT DELAY");
    p.button(82, 44, 96, 56, "-", gui.pressedButton() == kLess);
    const auto delay = std::to_string(delay_);
    p.text(101, 49, GuiText::label(delay));
    p.button(112, 44, 126, 56, "+", gui.pressedButton() == kMore);
    if (active) {
        p.button(6, 62, 85, 75, "DISCONNECT", gui.pressedButton() == kStop);
    } else {
        p.button(6, 62, 48, 75, "HOST", gui.pressedButton() == kHost);
        p.button(55, 62, 97, 75, "JOIN", gui.pressedButton() == kJoin);
        p.text(104, 67, "STARTS AT POWER-ON");
    }
    const auto status = gui.host().netplayStatus();
    p.text(6, 80, GuiText::label(status.substr(0, 37)));
    if (status.size() > 37) p.text(6, 88, GuiText::label(status.substr(37, 37)));
}

void NetplayScreen::click(Gui& gui, int x, int y) {
    editing_ = x >= 6 && x <= 229 && y >= 25 && y <= 38;
    if (gui.host().netplayActive()) {
        if (x >= 6 && x <= 85 && y >= 62 && y <= 75)
            gui.holdButton(6, 62, 85, 75, kStop);
        return;
    }
    if (y >= 44 && y <= 56) {
        if (x >= 82 && x <= 96) gui.holdButton(82, 44, 96, 56, kLess);
        if (x >= 112 && x <= 126) gui.holdButton(112, 44, 126, 56, kMore);
    }
    if (y >= 62 && y <= 75) {
        if (x >= 6 && x <= 48) gui.holdButton(6, 62, 48, 75, kHost);
        if (x >= 55 && x <= 97) gui.holdButton(55, 62, 97, 75, kJoin);
    }
}

void NetplayScreen::buttonReleased(Gui& gui, int button) {
    if (button == kStop) gui.host().stopNetplay();
    if (button == kHost || button == kJoin)
        gui.host().startNetplay(button == kHost, address_, delay_);
    if (button == kLess && delay_ > 0) --delay_;
    if (button == kMore) delay_ = std::min(delay_ + 1, emu::Rollback::kDelay);
}

void NetplayScreen::key(Gui& gui, GuiKey key, char value, char) {
    if (!editing_ || gui.host().netplayActive()) return;
    if (key == GuiKey::Enter) {
        editing_ = false;
    } else if (key == GuiKey::Backspace && !address_.empty()) {
        address_.pop_back();
    } else if (key == GuiKey::Character && address_.size() < 253 &&
               (std::isalnum(static_cast<unsigned char>(value)) || value == '.' ||
                value == '-' || value == ':')) {
        address_ += value;
    }
}

} // namespace retroz::gui
