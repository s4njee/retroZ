// A small software rasterizer for the high-resolution GUI themes: antialiased rectangles,
// rounded rectangles and circles, snapped lines, gradients, soft shadows and coverage masks
// (glyphs), drawn into a video::Frame of straight-alpha 0xAARRGGBB pixels.
//
// It uses only + - * / and sqrt, built without floating-point contraction (see CMakeLists.txt),
// so it draws the same pixels with every compiler and CPU, and themes can have golden images.
#pragma once

#include "video/Frame.h"

#include <cstdint>

namespace retroz::gui {

using Argb = std::uint32_t; // 0xAARRGGBB, straight (not premultiplied) alpha

constexpr Argb withAlpha(Argb color, std::uint8_t alpha) {
    return (color & 0x00FFFFFFu) | (static_cast<Argb>(alpha) << 24u);
}

// A rectangle in device pixels; edges may fall between pixels.
struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool operator==(const RectF&) const = default;
};

class Raster {
public:
    explicit Raster(video::Frame& target);

    int width() const { return static_cast<int>(target_.width); }
    int height() const { return static_cast<int>(target_.height); }

    void clear(Argb color = 0);

    // Drawing is limited to x0..x1-1, y0..y1-1 (and the surface).
    void setClip(int x0, int y0, int x1, int y1);
    void resetClip();

    // Blends `color` over one pixel with `coverage` (0..255) of its alpha.
    void blendPixel(int x, int y, Argb color, int coverage = 255);

    // Fills, with antialiased edges where they fall between pixels.
    void fillRect(const RectF& r, Argb color);
    void fillRoundRect(const RectF& r, float radius, Argb color);
    void fillCircle(float cx, float cy, float radius, Argb color);
    // A border `width` pixels wide, inside the shape's edge.
    void strokeRoundRect(const RectF& r, float radius, float width, Argb color);
    void strokeCircle(float cx, float cy, float radius, float width, Argb color);
    // A line `width` pixels thick from (ax, ay) to (bx, by), with round ends (icons: a close
    // cross, a check mark, chevrons).
    void strokeSegment(float ax, float ay, float bx, float by, float width, Argb color);

    // One-pixel lines on whole pixels, inclusive of both ends.
    void hline(int x0, int x1, int y, Argb color);
    void vline(int x, int y0, int y1, Argb color);

    // A rectangle shaded from `from` to `to`, top to bottom or left to right.
    void gradientRect(const RectF& r, Argb from, Argb to, bool vertical);

    // A soft shadow: the rounded rectangle blurred over `blur` pixels. Only the part outside
    // the rectangle is drawn, since what casts it covers the rest; with `inside`, all of it is,
    // for a shadow that lies lower than what casts it.
    void shadow(const RectF& r, float radius, float blur, Argb color, bool inside = false);

    // A coverage mask (a glyph), w x h bytes, its top-left pixel at (x, y).
    void mask(int x, int y, const std::uint8_t* coverage, int w, int h, int stride, Argb color);

    // A picture, its top-left pixel at (x, y), inside the rounded rectangle `shape`.
    void image(int x, int y, const video::Frame& picture, const RectF& shape, float radius);
    // Makes `area` see-through where it lies inside the rounded rectangle `shape`.
    void cut(const RectF& area, const RectF& shape, float radius);

private:
    // Fills the shape whose signed distance (negative inside) `sdf` gives for each pixel
    // centre, over the pixels in `bounds`. `solidSpan(py, lo, hi)` gives the pixel centres
    // lo..hi on row centre py that are surely covered (returning false for none), which are
    // filled without working out the distance, or with `skipSolid` left alone.
    template <typename Sdf, typename SolidSpan>
    void fillShape(const RectF& bounds, Argb color, Sdf sdf, SolidSpan solidSpan,
                   bool skipSolid = false);
    // Fills pixels x0..x1-1 of row y (already clipped) with full coverage.
    void fillSpan(int x0, int x1, int y, Argb color);
    Argb* row(int y);

    video::Frame& target_;
    int clipX0_ = 0, clipY0_ = 0, clipX1_ = 0, clipY1_ = 0;
};

} // namespace retroz::gui
