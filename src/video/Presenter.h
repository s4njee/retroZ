#pragma once

#include "video/Frame.h"
#include "video/Viewport.h"

namespace retroz::video {

// Draws frames to the current GL context with nearest-neighbor scaling.
// Requires a current GL 3.3 core (or 4.1 core on macOS) context for its whole lifetime.
class Presenter {
public:
    Presenter();
    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    bool ok() const { return program_ != 0; }

    // Uploads a frame. The texture grows as needed and is reused across frames.
    void upload(const Frame& frame);

    // Bilinear instead of nearest-neighbor scaling (VIDEO > BILINEAR FILTER).
    void setSmooth(bool smooth) const;

    // Clears the drawable to black and draws the last uploaded frame into `viewport`.
    void draw(int drawableWidth, int drawableHeight, const Rect& viewport) const;
    // Draws the last uploaded frame into `viewport` over what is already drawn, blended by
    // its alpha (the on-screen messages).
    void overlay(int drawableHeight, const Rect& viewport) const;

private:
    void drawQuad(int drawableHeight, const Rect& viewport, bool blend) const;

    unsigned program_ = 0;
    unsigned vao_ = 0;
    unsigned texture_ = 0;
    int uvScaleLocation_ = -1;
    int blendLocation_ = -1;
    unsigned textureWidth_ = 0;
    unsigned textureHeight_ = 0;
    unsigned frameWidth_ = 0;
    unsigned frameHeight_ = 0;
};

} // namespace retroz::video
