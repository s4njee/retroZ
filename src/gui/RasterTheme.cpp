#include "gui/RasterTheme.h"

#include <algorithm>
#include <cmath>

namespace retroz::gui {

void RasterTheme::beginFrame(video::Frame& surface, float unit) {
    raster_ = std::make_unique<Raster>(surface);
    unit_ = unit;
    raster_->clear();
}

void RasterTheme::endFrame() { raster_.reset(); }

float RasterTheme::zsnesWidth(std::string_view utf8) {
    return 6.0f * static_cast<float>(decodeUtf8(utf8).size());
}

int RasterTheme::lineWidth(float designPixels) const {
    return std::max(1, static_cast<int>(std::lround(dp(designPixels))));
}

RectF RasterTheme::snapped(float x, float y, float w, float h) const {
    const float x0 = std::round(px(x));
    const float y0 = std::round(px(y));
    return {x0, y0, std::round(px(x + w)) - x0, std::round(px(y + h)) - y0};
}

float RasterTheme::drawFitted(const Font& font, float x, float baseline, std::string_view utf8,
                              float size, float slot, Argb color, bool tabular) {
    const auto fitted = font.fit(utf8, size, px(slot), size - 1.0f, tabular);
    font.draw(raster(), px(x), px(baseline), fitted.text, fitted.size, color, tabular);
    return fitted.width;
}

} // namespace retroz::gui
