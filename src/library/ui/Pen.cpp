#include "library/ui/Pen.h"

#include "gui/Utf8.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace retroz::library::ui {

Fonts::Fonts()
    : fonts_{gui::Font(gui::embeddedFont(gui::FontFace::InterRegular)),
             gui::Font(gui::embeddedFont(gui::FontFace::InterMedium)),
             gui::Font(gui::embeddedFont(gui::FontFace::InterSemiBold))} {}

const gui::Font& Fonts::operator[](gui::FontFace face) const {
    switch (face) {
    case gui::FontFace::InterMedium: return fonts_[1];
    case gui::FontFace::InterSemiBold: return fonts_[2];
    default: return fonts_[0];
    }
}

float Pen::px(float v) const { return std::floor(v * scale_ + 0.5f); }

RectF Pen::toScreen(const RectF& r) const {
    const float x = px(r.x), y = px(r.y);
    return {x, y, px(r.right()) - x, px(r.bottom()) - y};
}

void Pen::clip(const RectF& r) {
    clip_ = r;
    const RectF s = toScreen(r);
    raster_.setClip(static_cast<int>(s.x), static_cast<int>(s.y), static_cast<int>(s.right()),
                    static_cast<int>(s.bottom()));
}

void Pen::resetClip() {
    raster_.resetClip();
    clip_ = {0, 0, static_cast<float>(raster_.width()) / scale_,
             static_cast<float>(raster_.height()) / scale_};
}

void Pen::fill(const RectF& r, Argb color, float radius) {
    raster_.fillRoundRect(toScreen(r), radius * scale_, color);
}

void Pen::border(const RectF& r, Argb color, float radius) {
    raster_.strokeRoundRect(toScreen(r), radius * scale_, std::max(px(1), 1.0f), color);
}

void Pen::shadow(const RectF& r, float radius, float down, float blur, Argb color) {
    raster_.shadow(toScreen({r.x, r.y + down, r.w, r.h}), radius * scale_, blur * scale_, color,
                   true);
}

void Pen::hline(float x, float right, float y, Argb color) {
    const float h = std::max(px(1), 1.0f);
    raster_.fillRect({px(x), px(y), px(right) - px(x), h}, color);
}

void Pen::vline(float x, float y, float bottom, Argb color) {
    const float w = std::max(px(1), 1.0f);
    raster_.fillRect({px(x), px(y), w, px(bottom) - px(y)}, color);
}

void Pen::focus(const RectF& r, float radius, bool flat) {
    border(r, xx::focus, radius);
    if (flat) return;
    const RectF s = toScreen(r);
    const float w = px(3);
    raster_.strokeRoundRect({s.x - w, s.y - w, s.w + 2 * w, s.h + 2 * w}, radius * scale_ + w, w,
                            xx::focusHalo);
}

float Pen::measure(std::string_view utf8, const xx::TextStyle& style) const {
    return fonts_[style.face].measure(utf8, style.size * scale_) / scale_;
}

float Pen::text(const RectF& box, std::string_view utf8, const xx::TextStyle& style, Argb color,
                Align align) {
    const auto& font = fonts_[style.face];
    const float size = style.size * scale_;
    const RectF s = toScreen(box);
    // Half a pixel to spare: a label that was measured to size its box must fit in it.
    const auto fitted = font.fit(utf8, size, s.w + 0.5f, size);
    const auto metrics = font.metrics(size);
    const float baseline = s.y + (s.h - (metrics.ascent + metrics.descent)) * 0.5f + metrics.ascent;
    float x = s.x;
    if (align == Align::Centre) x += std::floor((s.w - fitted.width) * 0.5f);
    if (align == Align::Right) x += s.w - fitted.width;
    font.draw(raster_, x, baseline, fitted.text, size, color);
    return fitted.width / scale_;
}

std::vector<std::string> Pen::wrap(std::string_view utf8, const xx::TextStyle& style,
                                   float width) const {
    std::vector<std::string> lines;
    std::string line;
    const auto fits = [&](std::string_view s) { return measure(s, style) <= width; };
    const auto end = [&] {
        lines.push_back(std::move(line));
        line.clear();
    };
    std::size_t i = 0;
    while (i < utf8.size()) {
        const std::size_t to = std::min(utf8.find_first_of(" \n", i), utf8.size());
        std::string_view word = utf8.substr(i, to - i);
        const std::string joined =
            line.empty() ? std::string(word) : line + " " + std::string(word);
        if (fits(joined)) {
            line = joined;
        } else {
            if (!line.empty()) end();
            while (!fits(word)) {
                std::size_t cut = gui::utf8Step(word, 0);
                for (std::size_t next = cut;
                     next < word.size() && fits(word.substr(0, next + gui::utf8Step(word, next)));
                     next = cut) {
                    cut = next + gui::utf8Step(word, next);
                }
                if (cut >= word.size()) break;
                lines.emplace_back(word.substr(0, cut));
                word.remove_prefix(cut);
            }
            line = word;
        }
        if (to < utf8.size() && utf8[to] == '\n') end();
        i = to + 1;
    }
    if (!line.empty()) end();
    return lines;
}

float Pen::paragraph(float x, float y, float width, std::string_view utf8,
                     const xx::TextStyle& style, Argb color, Align align) {
    const auto lines = wrap(utf8, style, width);
    float top = y;
    for (const auto& line : lines) {
        text({x, top, width, style.line}, line, style, color, align);
        top += style.line;
    }
    return top - y;
}

void Pen::icon(float x, float y, Icon which, Argb color, float side) {
    const int size = static_cast<int>(px(side));
    raster_.mask(static_cast<int>(px(x)), static_cast<int>(px(y)), iconMask(which, size).data(),
                 size, size, size, color);
}

Size fitted(Size picture, Size box) {
    if (picture.w <= 0 || picture.h <= 0 || box.w <= 0 || box.h <= 0) return {};
    const auto scaled = [](int a, int b, int c) { // a * b / c, rounded, at least 1
        const auto wide = static_cast<std::int64_t>(a) * b + c / 2;
        return std::max(static_cast<int>(wide / c), 1);
    };
    if (static_cast<std::int64_t>(picture.w) * box.h >=
        static_cast<std::int64_t>(picture.h) * box.w) {
        return {box.w, std::min(scaled(picture.h, box.w, picture.w), box.h)};
    }
    return {std::min(scaled(picture.w, box.h, picture.h), box.w), box.h};
}

void Pen::image(const RectF& box, const video::Frame& picture, float radius) {
    const RectF s = toScreen(box);
    const Size has{static_cast<int>(picture.width), static_cast<int>(picture.height)};
    const Size want = fitted(has, {static_cast<int>(s.w), static_cast<int>(s.h)});
    if (want.w == 0) return;
    const int x = static_cast<int>(s.x) + (static_cast<int>(s.w) - want.w) / 2;
    const int y = static_cast<int>(s.y) + (static_cast<int>(s.h) - want.h) / 2;
    if (want == has) {
        raster_.image(x, y, picture, s, radius * scale_);
        return;
    }
    video::Frame resized;
    resized.width = static_cast<unsigned>(want.w);
    resized.height = static_cast<unsigned>(want.h);
    resized.pixels.reserve(static_cast<std::size_t>(want.w) * static_cast<std::size_t>(want.h));
    for (int row = 0; row < want.h; ++row) {
        const auto* from = picture.pixels.data() +
                           static_cast<std::ptrdiff_t>(row * has.h / want.h) * picture.width;
        for (int column = 0; column < want.w; ++column) {
            resized.pixels.push_back(from[column * has.w / want.w]);
        }
    }
    raster_.image(x, y, resized, s, radius * scale_);
}

RectF Pen::cut(const RectF& box, Size picture, float radius) {
    const RectF s = toScreen(box);
    const Size want = fitted(picture, {static_cast<int>(s.w), static_cast<int>(s.h)});
    const RectF area{
        static_cast<float>(static_cast<int>(s.x) + (static_cast<int>(s.w) - want.w) / 2),
        static_cast<float>(static_cast<int>(s.y) + (static_cast<int>(s.h) - want.h) / 2),
        static_cast<float>(want.w), static_cast<float>(want.h)};
    raster_.cut(area, s, radius * scale_);
    return area;
}

} // namespace retroz::library::ui
