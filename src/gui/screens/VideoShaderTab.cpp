#include "gui/Gui.h"
#include "gui/screens/ConfigScreens.h"
#include "gui/screens/Screens.h"
#include "util/File.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace retroz::gui {
using widgets::inArea;

namespace {

constexpr int kShaderRows = 16;
constexpr int kShaderListY = 52;
constexpr int kParameterRows = 12;
constexpr int kParameterY = 68;

void moveCursor(int& cursor, int& view, int delta, int count, int rows) {
    cursor = std::clamp(cursor + delta, 0, std::max(0, count - 1));
    view = std::clamp(view, std::max(0, cursor - rows + 1), cursor);
}

} // namespace

void VideoScreen::listShaders(Gui& gui, std::filesystem::path dir) {
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) dir = gui.host().shaderDirectory();
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) dir = platform::homeDir();
    if (dir.empty()) dir = std::filesystem::current_path(ec);
    const auto abs = std::filesystem::absolute(dir, ec);
    if (!ec) dir = abs.lexically_normal();
    if (dir.has_relative_path() && !dir.has_filename()) dir = dir.parent_path();
    ListOptions options;
    options.volumes = gui.host().volumeRoots();
    options.isGame = [](const auto& path) { return file::extensionLower(path) == "slangp"; };
    shaderList_ = listDirectory(dir, options);
    shaderCursor_ = shaderView_ = 0;
    gui.doubleClickTicks() = 0;
}

void VideoScreen::chooseShader(Gui& gui) {
    if (!browseShaders_) return;
    const auto i = static_cast<std::size_t>(shaderCursor_);
    if (i < shaderList_.dirs.size()) {
        listShaders(gui, shaderList_.dirs[i].target);
    } else if (i - shaderList_.dirs.size() < shaderList_.names.size()) {
        const auto name = shaderList_.names[i - shaderList_.dirs.size()];
        gui.host().loadShader(shaderList_.dir / platform::pathFromUtf8(name));
        paramCursor_ = paramView_ = 0;
        browseShaders_ = false;
    }
}

void VideoScreen::drawShader(Gui& gui, Painter& p) {
    if (browseShaders_) {
        p.textYellow(8, 29, "SELECT A .SLANGP PRESET");
        p.text(8, 39, platform::pathToUtf8(shaderList_.dir), Ink::Label,
               {.maxChars = 36, .keepEnd = true});
        const int dirs = static_cast<int>(shaderList_.dirs.size());
        const int count = dirs + static_cast<int>(shaderList_.names.size());
        p.sunkenBox(5, kShaderListY - 2, 220, 179, false);
        if (count > 0) p.cursorBar(5, 220, kShaderListY + (shaderCursor_ - shaderView_) * 8, 7);
        for (int row = 0; row < kShaderRows && shaderView_ + row < count; ++row) {
            const int i = shaderView_ + row;
            const int y = kShaderListY + row * 8 + 1;
            if (i < dirs) {
                const auto& label = shaderList_.dirs[static_cast<std::size_t>(i)].label;
                p.text(10, y, "[" + label + "]", Ink::Heading, {.maxChars = 34});
            } else {
                auto name = shaderList_.shown[static_cast<std::size_t>(i - dirs)];
                if (name == "crt-royale.slangp" || name == "scalefx.slangp") name += " (HEAVY)";
                p.text(10, y, name, Ink::Label, {.maxChars = 34});
            }
        }
        p.button(155, 184, 220, 196, "OPEN", gui.pressedButton() == 22);
        p.text(8, 187, "ESC: BACK");
        return;
    }

    p.button(6, 29, 98, 41, "LOAD PRESET...", gui.pressedButton() == 20);
    p.button(166, 29, 220, 41, "CLEAR", gui.pressedButton() == 21);
    const auto& path = gui.settings().video.shaderPreset;
    const auto name = platform::pathToUtf8(platform::pathFromUtf8(path).filename());
    p.text(8, 45, name.empty() ? "NO PRESET" : name, Ink::Heading, {.maxChars = 35});
    const auto params = gui.host().shaderParameters();
    if (params.empty()) return;
    const int count = static_cast<int>(params.size());
    if (paramCursor_ >= count) paramCursor_ = paramView_ = 0;
    const auto& selected = params[static_cast<std::size_t>(paramCursor_)];
    p.text(8, 56, selected.label, Ink::Heading, {.maxChars = 35});
    p.sunkenBox(5, kParameterY - 2, 220, 163, false);
    p.cursorBar(5, 220, kParameterY + (paramCursor_ - paramView_) * 8, 7);
    for (int row = 0; row < kParameterRows && paramView_ + row < count; ++row) {
        const auto& param = params[static_cast<std::size_t>(paramView_ + row)];
        const int y = kParameterY + row * 8 + 1;
        p.text(8, y, param.label, Ink::Label, {.maxChars = 25});
        p.text(164, y, std::format("{:.5g}", param.value), Ink::Label, {.maxChars = 9});
    }
    const float range = selected.maximum - selected.minimum;
    const int position =
        range > 0
            ? static_cast<int>(std::lround(
                  std::clamp((selected.value - selected.minimum) / range, 0.0f, 1.0f) * 134.0f))
            : 0;
    p.slider(9, 134, 173, position, GuiText::label(""));
    p.button(150, 167, 220, 179, "DEFAULT", gui.pressedButton() == 23);
    p.button(111, 184, 220, 196, "SAVE CHANGES", gui.pressedButton() == 24);
}

void VideoScreen::clickShader(Gui& gui, int x, int y) {
    const auto hold = [&](int x1, int y1, int x2, int y2, int id) {
        if (inArea(x, y, x1, y1, x2, y2)) gui.holdButton(x1, y1, x2, y2, id);
    };
    if (browseShaders_) {
        if (inArea(x, y, 5, kShaderListY, 220, 179)) {
            const int row = (y - kShaderListY) / 8 + shaderView_;
            if (row < static_cast<int>(shaderList_.dirs.size() + shaderList_.names.size())) {
                if (shaderCursor_ == row && gui.doubleClickTicks() != 0) {
                    gui.doubleClickTicks() = 0;
                    chooseShader(gui);
                } else {
                    shaderCursor_ = row;
                    gui.doubleClickTicks() = 30;
                }
            }
        }
        hold(155, 184, 220, 196, 22);
        return;
    }
    hold(6, 29, 98, 41, 20);
    hold(166, 29, 220, 41, 21);
    const auto params = gui.host().shaderParameters();
    if (params.empty()) return;
    hold(150, 167, 220, 179, 23);
    hold(111, 184, 220, 196, 24);
    if (inArea(x, y, 5, kParameterY, 220, 163)) {
        const int row = (y - kParameterY) / 8 + paramView_;
        if (row < static_cast<int>(params.size())) paramCursor_ = row;
    } else if (inArea(x, y, 9, 167, 143, 180) &&
               static_cast<std::size_t>(paramCursor_) < params.size()) {
        const auto& p = params[static_cast<std::size_t>(paramCursor_)];
        const float offset = static_cast<float>(x - 9) / 134.0f * (p.maximum - p.minimum);
        const float step = p.step > 0 ? p.step : (p.maximum - p.minimum) / 100.0f;
        const float value = x == 143   ? p.maximum
                            : step > 0 ? p.minimum + std::round(offset / step) * step
                                       : p.minimum;
        gui.host().setShaderParameter(static_cast<std::size_t>(paramCursor_), value);
        gui.holdBox(9, 167, 143, 180);
    }
}

void VideoScreen::stepShader(Gui& gui, int delta) {
    if (browseShaders_) {
        moveCursor(shaderCursor_, shaderView_, delta,
                   static_cast<int>(shaderList_.dirs.size() + shaderList_.names.size()),
                   kShaderRows);
    } else {
        moveCursor(paramCursor_, paramView_, delta,
                   static_cast<int>(gui.host().shaderParameters().size()), kParameterRows);
    }
}

void VideoScreen::adjustShader(Gui& gui, int direction) {
    const auto params = gui.host().shaderParameters();
    const auto i = static_cast<std::size_t>(paramCursor_);
    if (i >= params.size()) return;
    const auto& p = params[i];
    const float step = p.step > 0 ? p.step : (p.maximum - p.minimum) / 100.0f;
    gui.host().setShaderParameter(i, p.value + step * static_cast<float>(direction));
}

void VideoScreen::keyShader(Gui& gui, GuiKey key, char upper) {
    const int rows = browseShaders_ ? kShaderRows : kParameterRows;
    if (key == GuiKey::Up) stepShader(gui, -1);
    if (key == GuiKey::Down) stepShader(gui, 1);
    if (key == GuiKey::PageUp) stepShader(gui, -rows);
    if (key == GuiKey::PageDown) stepShader(gui, rows);
    if (browseShaders_) {
        if (key == GuiKey::Escape) browseShaders_ = false;
        if (key == GuiKey::Enter || key == GuiKey::Right) chooseShader(gui);
        if (key == GuiKey::Backspace || key == GuiKey::Left)
            listShaders(gui, shaderList_.dir.parent_path());
    } else {
        if (key == GuiKey::Left) adjustShader(gui, -1);
        if (key == GuiKey::Right) adjustShader(gui, 1);
        if (key == GuiKey::Enter || upper == 'L') buttonReleased(gui, 20);
        if (upper == 'C') buttonReleased(gui, 21);
        if (upper == 'D') buttonReleased(gui, 23);
        if (upper == 'S') buttonReleased(gui, 24);
    }
}

void VideoScreen::shaderButton(Gui& gui, int button) {
    switch (button) {
    case 20: {
        auto dir = shaderList_.dir;
        const auto& path = gui.settings().video.shaderPreset;
        if (dir.empty() && !path.empty()) dir = platform::pathFromUtf8(path).parent_path();
        listShaders(gui, dir);
        browseShaders_ = true;
        break;
    }
    case 21: gui.host().loadShader({}); break;
    case 22: chooseShader(gui); break;
    case 23: {
        const auto params = gui.host().shaderParameters();
        if (const auto i = static_cast<std::size_t>(paramCursor_); i < params.size())
            gui.host().setShaderParameter(i, params[i].initial);
        break;
    }
    case 24: gui.host().saveShader(); break;
    }
}

} // namespace retroz::gui
