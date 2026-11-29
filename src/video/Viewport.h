#pragma once

namespace retroz::video {

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    bool operator==(const Rect&) const = default;
};

enum class ScaleMode {
    AspectFit, // largest image with the core's aspect ratio that fits (default)
    Integer,   // largest whole-number multiple of the native height; falls back to AspectFit
    Stretch,   // fill the window, ignoring aspect
};

// Where to draw a `contentWidth` x `contentHeight` image with display aspect ratio `aspect`
// inside a `windowWidth` x `windowHeight` drawable (all in physical pixels). The result is
// centered, so the remaining space becomes letterbox/pillarbox bars.
// `aspect` <= 0 means "use contentWidth / contentHeight".
Rect computeViewport(int windowWidth, int windowHeight, int contentWidth, int contentHeight,
                     double aspect, ScaleMode mode);

} // namespace retroz::video
