// What the high-resolution themes share: the surface they draw on for a frame, the scale from
// GUI units to device pixels, and text fitted into the room ZSNES's layout gives it.
#pragma once

#include "gui/Font.h"
#include "gui/Raster.h"
#include "gui/Theme.h"

#include <memory>
#include <string_view>

namespace retroz::gui {

class RasterTheme : public Theme {
public:
    bool highResolution() const override { return true; }
    bool systemCursor() const override { return true; }
    void beginFrame(video::Frame& surface, float unit) override;
    void endFrame() override;

    // The width ZSNES's 6-unit monospace font gives `text`: the room a theme fits it into.
    static float zsnesWidth(std::string_view utf8);

protected:
    Raster& raster() { return *raster_; } // between beginFrame and endFrame
    float unit() const { return unit_; }
    // GUI units to device pixels.
    float px(float units) const { return units * unit_; }
    // Design pixels (one 96-DPI pixel, two per GUI unit at the 2x design scale) to device
    // pixels.
    float dp(float designPixels) const { return designPixels * unit_ * 0.5f; }
    // A line `designPixels` thick in whole device pixels, at least one.
    int lineWidth(float designPixels = 1) const;
    // The rectangle x..x+w, y..y+h in GUI units, its edges on whole device pixels.
    RectF snapped(float x, float y, float w, float h) const;

    // Draws `utf8` with its left edge at GUI x and its baseline at GUI y, fitted into `slot`
    // units (shrunk a pixel, then cut with an ellipsis). Returns the width drawn, in pixels.
    float drawFitted(const Font& font, float x, float baseline, std::string_view utf8, float size,
                     float slot, Argb color, bool tabular = false);

private:
    std::unique_ptr<Raster> raster_;
    float unit_ = 1;
};

} // namespace retroz::gui
