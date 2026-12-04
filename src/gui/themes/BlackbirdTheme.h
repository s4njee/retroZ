// The Blackbird theme: the GUI in the Blackbird design system's look (docs/themes-plan.md,
// E11.4). Dark or light surfaces separated by hairlines, IBM Plex Sans, one accent color, and
// sentence-case labels. Every widget is drawn in the rectangle ZSNES's layout gives it, so
// clicks and keys work as they do in the ZSNES theme.
#pragma once

#include "config/Settings.h"
#include "gui/RasterTheme.h"
#include "gui/themes/BlackbirdTokens.h"

#include <memory>
#include <span>
#include <string_view>

namespace retroz::gui {

class BlackbirdTheme final : public RasterTheme {
public:
    BlackbirdTheme(bool dark, config::ThemeAccent accent);
    ~BlackbirdTheme() override;

    std::unique_ptr<Painter> window(int x, int y, int width, int height, int depth,
                                    std::string_view title) override;
    void menuBar(const MenuBar& bar, MenuId open, int row, int pressedButton,
                 WindowButtons buttons) override;
    void bindingPrompt(std::span<const OwnedText> lines, bool large) override;
    void pointer(int, int, bool) override {} // the system's cursor
    void message(GuiText text) override;
    void backdropPalette(std::span<std::uint32_t, 256> palette, bool gameShown) override;
    void beginFrame(video::Frame& surface, float unit) override;

    bool dark() const { return dark_; }
    const blackbird::Colors& colors() const { return c_; }
    const blackbird::Accent& accent() const { return a_; }

    // How a run of text sits in its slot.
    enum class Align : std::uint8_t { Left, Center, Right };

private:
    friend class BlackbirdPainter;

    const Font& font(int weight) const;
    float size(const blackbird::TextStyle& style) const { return dp(style.size); }
    // The baseline that centres capitals on `centerY` (GUI units).
    float baseline(float centerY, float deviceSize) const;
    // Draws one line of text in `style`, fitted into `slot` units from x (GUI units), centred
    // on centerY. Returns its left edge and width in device pixels.
    struct Drawn {
        float left = 0, width = 0, size = 0;
        std::string text;
    };
    Drawn text(std::string_view utf8, float x, float centerY, const blackbird::TextStyle& style,
               Argb color, float slot, Align align = Align::Left, bool tabular = false,
               bool keepEnd = false);
    // CSS's `outline: 2px solid focus-ring; outline-offset: 1px` around a rectangle (device
    // pixels).
    void focusRing(const RectF& r, float radiusDp);
    // A box-shadow token under a rectangle (device pixels).
    void shadow(const RectF& r, float radiusDp, const blackbird::Shadow& s);
    // Glyphs drawn as strokes: ✕, a check mark, chevrons.
    void cross(float cx, float cy, float half, Argb color);
    void chevron(float cx, float cy, float half, bool up, Argb color);

    bool dark_;
    const blackbird::Colors& c_;
    const blackbird::Accent& a_;
    bool gameShown_ = false;
    std::unique_ptr<Font> regular_, medium_, semibold_;
};

} // namespace retroz::gui
