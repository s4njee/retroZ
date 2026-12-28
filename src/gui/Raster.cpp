#include "gui/Raster.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace retroz::gui {
namespace {

// x / 255, rounded, for x up to 255 * 255.
constexpr std::uint32_t div255(std::uint32_t x) { return ((x + 128) * 257) >> 16u; }

int toCoverage(float c) {
    if (c <= 0.0f) return 0;
    if (c >= 1.0f) return 255;
    return static_cast<int>(std::lround(c * 255.0f));
}

// The signed distance from (px, py) to a rounded rectangle; negative inside.
float roundedSdf(float px, float py, const RectF& r, float radius) {
    const float cx = r.x + r.w * 0.5f;
    const float cy = r.y + r.h * 0.5f;
    const float qx = std::fabs(px - cx) - (r.w * 0.5f - radius);
    const float qy = std::fabs(py - cy) - (r.h * 0.5f - radius);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - radius;
}

float clampRadius(const RectF& r, float radius) {
    return std::clamp(radius, 0.0f, std::min(r.w, r.h) * 0.5f);
}

// The pixel centres on row centre py that are at least half a pixel inside the rounded
// rectangle.
bool solidSpanIn(float py, const RectF& r, float radius, float& lo, float& hi) {
    if (py < r.y + 0.5f || py > r.bottom() - 0.5f) return false;
    const bool straight = py >= r.y + radius + 0.5f && py <= r.bottom() - radius - 0.5f;
    const float inset = straight ? 0.5f : radius + 0.5f;
    lo = r.x + inset;
    hi = r.right() - inset;
    return lo <= hi;
}

std::uint32_t lerpChannel(std::uint32_t a, std::uint32_t b, std::uint32_t t, std::uint32_t n) {
    return (a * (n - t) + b * t + n / 2) / n;
}

Argb lerpColor(Argb a, Argb b, std::uint32_t t, std::uint32_t n) {
    Argb out = 0;
    for (unsigned shift : {0u, 8u, 16u, 24u}) {
        out |= lerpChannel((a >> shift) & 0xFFu, (b >> shift) & 0xFFu, t, n) << shift;
    }
    return out;
}

// Blends `color` over `d` with `coverage` (0..255) of its alpha.
inline void blendInto(Argb& d, Argb color, std::uint32_t coverage) {
    const std::uint32_t sa = div255((color >> 24u) * coverage);
    if (sa == 0) return;
    const std::uint32_t da = d >> 24u;
    if (sa == 255 || da == 0) { // covers it, or over nothing: the color with its own alpha
        d = (color & 0x00FFFFFFu) | (sa << 24u);
        return;
    }
    if (da == 255) { // over an opaque pixel
        Argb out = 0xFF000000u;
        for (unsigned shift : {0u, 8u, 16u}) {
            const std::uint32_t sc = (color >> shift) & 0xFFu;
            const std::uint32_t dc = (d >> shift) & 0xFFu;
            out |= div255(sc * sa + dc * (255 - sa)) << shift;
        }
        d = out;
        return;
    }
    // Straight alpha over straight alpha: the destination's share is da * (1 - sa).
    const std::uint32_t dShare = div255(da * (255 - sa));
    const std::uint32_t oa = sa + dShare;
    Argb out = oa << 24u;
    for (unsigned shift : {0u, 8u, 16u}) {
        const std::uint32_t sc = (color >> shift) & 0xFFu;
        const std::uint32_t dc = (d >> shift) & 0xFFu;
        out |= ((sc * sa + dc * dShare + oa / 2) / oa) << shift;
    }
    d = out;
}

} // namespace

Raster::Raster(video::Frame& target) : target_(target) { resetClip(); }

void Raster::clear(Argb color) { std::ranges::fill(target_.pixels, color); }

void Raster::setClip(int x0, int y0, int x1, int y1) {
    clipX0_ = std::clamp(x0, 0, width());
    clipY0_ = std::clamp(y0, 0, height());
    clipX1_ = std::clamp(x1, clipX0_, width());
    clipY1_ = std::clamp(y1, clipY0_, height());
}

void Raster::resetClip() { setClip(0, 0, width(), height()); }

void Raster::blendPixel(int x, int y, Argb color, int coverage) {
    if (x < clipX0_ || x >= clipX1_ || y < clipY0_ || y >= clipY1_ || coverage <= 0) return;
    blendInto(
        target_.pixels[static_cast<std::size_t>(y) * target_.width + static_cast<unsigned>(x)],
        color, static_cast<std::uint32_t>(std::min(coverage, 255)));
}

Argb* Raster::row(int y) {
    return target_.pixels.data() + static_cast<std::ptrdiff_t>(y) * target_.width;
}

void Raster::fillSpan(int x0, int x1, int y, Argb color) {
    if (x1 <= x0) return;
    Argb* p = row(y);
    if ((color >> 24u) == 0xFFu) {
        std::fill(p + x0, p + x1, color);
        return;
    }
    for (int x = x0; x < x1; ++x) blendInto(p[x], color, 255);
}

template <typename Sdf, typename SolidSpan>
void Raster::fillShape(const RectF& bounds, Argb color, Sdf sdf, SolidSpan solidSpan,
                       bool skipSolid) {
    const int x0 = std::max(clipX0_, static_cast<int>(std::floor(bounds.x)));
    const int y0 = std::max(clipY0_, static_cast<int>(std::floor(bounds.y)));
    const int x1 = std::min(clipX1_, static_cast<int>(std::ceil(bounds.right())));
    const int y1 = std::min(clipY1_, static_cast<int>(std::ceil(bounds.bottom())));
    if (x1 <= x0 || y1 <= y0) return;
    for (int y = y0; y < y1; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        // Pixel x's centre is x + 0.5, so centres lo..hi are pixels ceil(lo - 0.5) and up.
        int s0 = x1;
        int s1 = x1;
        float lo = 0, hi = 0;
        if (solidSpan(py, lo, hi)) {
            s0 = std::clamp(static_cast<int>(std::ceil(lo - 0.5f)), x0, x1);
            s1 = std::clamp(static_cast<int>(std::floor(hi - 0.5f)) + 1, s0, x1);
        }
        Argb* p = row(y);
        const auto edge = [&](int x) {
            const int c = toCoverage(0.5f - sdf(static_cast<float>(x) + 0.5f, py));
            if (c > 0) blendInto(p[x], color, static_cast<std::uint32_t>(c));
        };
        for (int x = x0; x < s0; ++x) edge(x);
        if (!skipSolid) fillSpan(s0, s1, y, color);
        for (int x = s1; x < x1; ++x) edge(x);
    }
}

void Raster::fillRect(const RectF& r, Argb color) { fillRoundRect(r, 0.0f, color); }

void Raster::fillRoundRect(const RectF& r, float radius, Argb color) {
    if (r.w <= 0 || r.h <= 0) return;
    const float rad = clampRadius(r, radius);
    fillShape(
        r, color, [&](float px, float py) { return roundedSdf(px, py, r, rad); },
        [&](float py, float& lo, float& hi) { return solidSpanIn(py, r, rad, lo, hi); });
}

void Raster::strokeRoundRect(const RectF& r, float radius, float width, Argb color) {
    if (r.w <= 0 || r.h <= 0 || width <= 0) return;
    const float rad = clampRadius(r, radius);
    const RectF inner{r.x + width, r.y + width, r.w - 2 * width, r.h - 2 * width};
    const float innerRad = std::max(rad - width, 0.0f);
    const bool hollow = inner.w > 0 && inner.h > 0;
    // Pixels well inside the inner edge aren't part of the border: skip them.
    fillShape(
        r, color,
        [&](float px, float py) {
            const float outer = roundedSdf(px, py, r, rad);
            if (!hollow) return outer;
            return std::max(outer, -roundedSdf(px, py, inner, innerRad));
        },
        [&](float py, float& lo, float& hi) {
            return hollow && solidSpanIn(py, inner, innerRad, lo, hi);
        },
        true);
}

void Raster::fillCircle(float cx, float cy, float radius, Argb color) {
    fillRoundRect({cx - radius, cy - radius, 2 * radius, 2 * radius}, radius, color);
}

void Raster::strokeCircle(float cx, float cy, float radius, float width, Argb color) {
    strokeRoundRect({cx - radius, cy - radius, 2 * radius, 2 * radius}, radius, width, color);
}

void Raster::strokeSegment(float ax, float ay, float bx, float by, float width, Argb color) {
    if (width <= 0) return;
    const float r = width * 0.5f;
    const float dx = bx - ax;
    const float dy = by - ay;
    const float lengthSq = dx * dx + dy * dy;
    const RectF bounds{std::min(ax, bx) - r - 1, std::min(ay, by) - r - 1,
                       std::fabs(dx) + 2 * r + 2, std::fabs(dy) + 2 * r + 2};
    fillShape(
        bounds, color,
        [&](float px, float py) {
            const float qx = px - ax;
            const float qy = py - ay;
            const float h =
                lengthSq > 0 ? std::clamp((qx * dx + qy * dy) / lengthSq, 0.0f, 1.0f) : 0.0f;
            const float ex = qx - dx * h;
            const float ey = qy - dy * h;
            return std::sqrt(ex * ex + ey * ey) - r;
        },
        [](float, float&, float&) { return false; });
}

void Raster::hline(int x0, int x1, int y, Argb color) {
    if (x1 < x0) std::swap(x0, x1);
    for (int x = x0; x <= x1; ++x) blendPixel(x, y, color);
}

void Raster::vline(int x, int y0, int y1, Argb color) {
    if (y1 < y0) std::swap(y0, y1);
    for (int y = y0; y <= y1; ++y) blendPixel(x, y, color);
}

void Raster::gradientRect(const RectF& r, Argb from, Argb to, bool vertical) {
    const int originX = static_cast<int>(std::lround(r.x));
    const int originY = static_cast<int>(std::lround(r.y));
    const int x0 = std::max(clipX0_, originX);
    const int y0 = std::max(clipY0_, originY);
    const int x1 = std::min(clipX1_, static_cast<int>(std::lround(r.right())));
    const int y1 = std::min(clipY1_, static_cast<int>(std::lround(r.bottom())));
    if (x1 <= x0 || y1 <= y0) return;
    const auto steps =
        static_cast<std::uint32_t>(std::max(1, vertical ? static_cast<int>(std::lround(r.h)) - 1
                                                        : static_cast<int>(std::lround(r.w)) - 1));
    const auto at = [&](int offset) {
        return lerpColor(from, to,
                         static_cast<std::uint32_t>(std::clamp(offset, 0, static_cast<int>(steps))),
                         steps);
    };
    if (vertical) {
        for (int y = y0; y < y1; ++y) fillSpan(x0, x1, y, at(y - originY));
        return;
    }
    std::vector<Argb> columns;
    columns.reserve(static_cast<std::size_t>(x1 - x0));
    for (int x = x0; x < x1; ++x) columns.push_back(at(x - originX));
    for (int y = y0; y < y1; ++y) {
        Argb* p = row(y);
        for (int x = x0; x < x1; ++x)
            blendInto(p[x], columns[static_cast<std::size_t>(x - x0)], 255);
    }
}

void Raster::shadow(const RectF& r, float radius, float blur, Argb color, bool inside) {
    // A line can still cast a blurred shadow.
    if (r.w < 0 || r.h < 0) return;
    if (blur <= 0) {
        fillRoundRect(r, radius, color);
        return;
    }
    // The blurred rectangle as a product of two one-dimensional falloffs (exact for a box blur
    // of a rectangle, and close enough at rounded corners): a smoothstep across the blur, half
    // strength at the edge.
    const float half = blur * 0.5f;
    const auto falloff = [&](float p, float lo, float hi) {
        const float d = std::max(lo - p, p - hi); // distance outside lo..hi, negative inside
        const float t = std::clamp((d + half) / blur, 0.0f, 1.0f);
        return 1.0f - t * t * (3.0f - 2.0f * t);
    };
    const int x0 = std::max(clipX0_, static_cast<int>(std::floor(r.x - half)));
    const int y0 = std::max(clipY0_, static_cast<int>(std::floor(r.y - half)));
    const int x1 = std::min(clipX1_, static_cast<int>(std::ceil(r.right() + half)));
    const int y1 = std::min(clipY1_, static_cast<int>(std::ceil(r.bottom() + half)));
    if (x1 <= x0 || y1 <= y0) return;
    // The falloffs as 0..255, so each pixel's coverage is one integer product.
    std::vector<std::uint32_t> fx;
    fx.reserve(static_cast<std::size_t>(x1 - x0));
    for (int x = x0; x < x1; ++x) {
        fx.push_back(static_cast<std::uint32_t>(
            toCoverage(falloff(static_cast<float>(x) + 0.5f, r.x, r.right()))));
    }
    const float rad = clampRadius(r, radius);
    for (int y = y0; y < y1; ++y) {
        const float py = static_cast<float>(y) + 0.5f;
        const auto fy = static_cast<std::uint32_t>(toCoverage(falloff(py, r.y, r.bottom())));
        if (fy == 0) continue;
        // What casts the shadow covers its inside: skip it.
        int s0 = x1;
        int s1 = x1;
        float lo = 0, hi = 0;
        if (!inside && solidSpanIn(py, r, rad, lo, hi)) {
            s0 = std::clamp(static_cast<int>(std::ceil(lo - 0.5f)), x0, x1);
            s1 = std::clamp(static_cast<int>(std::floor(hi - 0.5f)) + 1, s0, x1);
        }
        Argb* p = row(y);
        for (int x = x0; x < x1; ++x) {
            if (x == s0) x = s1;
            if (x >= x1) break;
            const std::uint32_t c = div255(fx[static_cast<std::size_t>(x - x0)] * fy);
            if (c > 0) blendInto(p[x], color, c);
        }
    }
}

void Raster::mask(int x, int y, const std::uint8_t* coverage, int w, int h, int stride,
                  Argb color) {
    const int c0 = std::max(0, clipX0_ - x);
    const int c1 = std::min(w, clipX1_ - x);
    const int r0 = std::max(0, clipY0_ - y);
    const int r1 = std::min(h, clipY1_ - y);
    for (int r = r0; r < r1; ++r) {
        const std::uint8_t* src = coverage + static_cast<std::ptrdiff_t>(r) * stride;
        Argb* p = row(y + r) + x;
        for (int c = c0; c < c1; ++c) {
            if (src[c] != 0) blendInto(p[c], color, src[c]);
        }
    }
}

void Raster::image(int x, int y, const video::Frame& picture, const RectF& shape, float radius) {
    const int x0 = std::max({clipX0_, x, static_cast<int>(std::floor(shape.x))});
    const int y0 = std::max({clipY0_, y, static_cast<int>(std::floor(shape.y))});
    const int x1 = std::min(
        {clipX1_, x + static_cast<int>(picture.width), static_cast<int>(std::ceil(shape.right()))});
    const int y1 = std::min({clipY1_, y + static_cast<int>(picture.height),
                             static_cast<int>(std::ceil(shape.bottom()))});
    if (x0 >= x1 || y0 >= y1) return;
    const float rad = clampRadius(shape, radius);
    for (int py = y0; py < y1; ++py) {
        const Argb* from =
            picture.pixels.data() + static_cast<std::ptrdiff_t>(py - y) * picture.width - x;
        Argb* to = row(py);
        const float cy = static_cast<float>(py) + 0.5f;
        float lo = 0, hi = 0;
        int s0 = x1, s1 = x1;
        if (solidSpanIn(cy, shape, rad, lo, hi)) {
            s0 = std::clamp(static_cast<int>(std::ceil(lo - 0.5f)), x0, x1);
            s1 = std::clamp(static_cast<int>(std::floor(hi - 0.5f)) + 1, s0, x1);
        }
        for (int px = x0; px < x1; ++px) {
            if (px == s0) {
                for (; px < s1; ++px) {
                    if ((from[px] >> 24u) == 0xFFu)
                        to[px] = from[px];
                    else
                        blendInto(to[px], from[px], 255);
                }
                if (px >= x1) break;
            }
            const int c =
                toCoverage(0.5f - roundedSdf(static_cast<float>(px) + 0.5f, cy, shape, rad));
            if (c > 0) blendInto(to[px], from[px], static_cast<std::uint32_t>(c));
        }
    }
}

void Raster::cut(const RectF& area, const RectF& shape, float radius) {
    const int x0 = std::max(clipX0_, static_cast<int>(std::floor(std::max(area.x, shape.x))));
    const int y0 = std::max(clipY0_, static_cast<int>(std::floor(std::max(area.y, shape.y))));
    const int x1 =
        std::min(clipX1_, static_cast<int>(std::ceil(std::min(area.right(), shape.right()))));
    const int y1 =
        std::min(clipY1_, static_cast<int>(std::ceil(std::min(area.bottom(), shape.bottom()))));
    const float rad = clampRadius(shape, radius);
    for (int y = y0; y < y1; ++y) {
        Argb* to = row(y);
        const float cy = static_cast<float>(y) + 0.5f;
        for (int x = x0; x < x1; ++x) {
            const int c =
                toCoverage(0.5f - roundedSdf(static_cast<float>(x) + 0.5f, cy, shape, rad));
            const auto left = static_cast<std::uint32_t>(255 - c);
            to[x] = (((to[x] >> 24u) * left + 127) / 255) << 24u | (to[x] & 0xFFFFFFu);
        }
    }
}

} // namespace retroz::gui
