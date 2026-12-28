// Draws the library: boxes, text, icons and pictures, placed in the design's pixels and drawn at
// the screen's, so everything is sharp at any scale. Edges fall on whole pixels.
#pragma once

#include "gui/Font.h"
#include "gui/Raster.h"
#include "library/ui/Icons.h"
#include "library/ui/Tokens.h"
#include "video/Frame.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace retroz::library::ui {

using gui::Argb;
using gui::RectF;

inline bool contains(const RectF& r, float x, float y) {
    return x >= r.x && y >= r.y && x < r.right() && y < r.bottom();
}
inline RectF inset(const RectF& r, float by) {
    return {r.x + by, r.y + by, r.w - 2 * by, r.h - 2 * by};
}

struct Size {
    int w = 0, h = 0;
    auto operator<=>(const Size&) const = default;
};

class Fonts {
public:
    Fonts();
    const gui::Font& operator[](gui::FontFace face) const;

private:
    std::array<gui::Font, 3> fonts_;
};

enum class Align { Left, Centre, Right };

class Pen {
public:
    Pen(video::Frame& target, const Fonts& fonts, float scale)
        : raster_(target), fonts_(fonts), scale_(scale) {
        resetClip();
    }

    float scale() const { return scale_; }
    void clear(Argb color) { raster_.clear(color); }
    // Limits drawing to `r`; resetClip() ends that.
    void clip(const RectF& r);
    void resetClip();
    const RectF& clipped() const { return clip_; }

    void fill(const RectF& r, Argb color, float radius = 0);
    void border(const RectF& r, Argb color, float radius = 0);
    void shadow(const RectF& r, float radius, float down, float blur, Argb color);
    void hline(float x, float right, float y, Argb color);
    void vline(float x, float y, float bottom, Argb color);
    // xxplorer's focus ring: a line on the edge, and a halo around it unless `flat`.
    void focus(const RectF& r, float radius, bool flat = false);

    // A line of text in `box`, centred in its height, and cut with an ellipsis if it is wider.
    // Returns its width.
    float text(const RectF& box, std::string_view utf8, const xx::TextStyle& style, Argb color,
               Align align = Align::Left);
    float measure(std::string_view utf8, const xx::TextStyle& style) const;
    // The lines `utf8` takes at `width`. Words longer than a line are broken.
    std::vector<std::string> wrap(std::string_view utf8, const xx::TextStyle& style,
                                  float width) const;
    // Draws them, each in the style's line height. Returns the height.
    float paragraph(float x, float y, float width, std::string_view utf8,
                    const xx::TextStyle& style, Argb color, Align align = Align::Left);

    void icon(float x, float y, Icon which, Argb color, float side = xx::sizeIcon);
    // The picture in the middle of `box`, which clips it to rounded corners. It is drawn as it
    // is if it has the size fitted() gives, and resized roughly otherwise.
    void image(const RectF& box, const video::Frame& picture, float radius);

    // Makes the place see-through where image() would draw a picture of that size, for a video
    // that is drawn below. Returns it in the screen's pixels.
    RectF cut(const RectF& box, Size picture, float radius);

    RectF toScreen(const RectF& r) const;

private:
    float px(float v) const;
    gui::Raster raster_;
    const Fonts& fonts_;
    float scale_;
    RectF clip_;
};

// The largest size with a picture's proportions that fits in `box`.
Size fitted(Size picture, Size box);

} // namespace retroz::library::ui
