#include "video/Viewport.h"

#include <algorithm>
#include <cmath>

namespace retroz::video {
namespace {

Rect centered(int windowWidth, int windowHeight, int width, int height) {
    return Rect{(windowWidth - width) / 2, (windowHeight - height) / 2, width, height};
}

Rect aspectFit(int windowWidth, int windowHeight, double aspect) {
    int width = windowWidth;
    int height = static_cast<int>(std::lround(windowWidth / aspect));
    if (height > windowHeight) {
        height = windowHeight;
        width = static_cast<int>(std::lround(windowHeight * aspect));
    }
    return centered(windowWidth, windowHeight, std::max(width, 1), std::max(height, 1));
}

} // namespace

Rect computeViewport(int windowWidth, int windowHeight, int contentWidth, int contentHeight,
                     double aspect, ScaleMode mode) {
    if (windowWidth <= 0 || windowHeight <= 0 || contentWidth <= 0 || contentHeight <= 0) {
        return Rect{0, 0, std::max(windowWidth, 0), std::max(windowHeight, 0)};
    }
    if (aspect <= 0.0) aspect = static_cast<double>(contentWidth) / contentHeight;

    switch (mode) {
    case ScaleMode::Stretch: return Rect{0, 0, windowWidth, windowHeight};

    case ScaleMode::Integer: {
        for (int scale = windowHeight / contentHeight; scale >= 1; --scale) {
            const int height = contentHeight * scale;
            const int width = static_cast<int>(std::lround(height * aspect));
            if (width <= windowWidth) return centered(windowWidth, windowHeight, width, height);
        }
        return aspectFit(windowWidth, windowHeight, aspect); // window smaller than 1x
    }

    case ScaleMode::AspectFit: break;
    }
    return aspectFit(windowWidth, windowHeight, aspect);
}

} // namespace retroz::video
