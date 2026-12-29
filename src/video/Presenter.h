#pragma once

#include "video/Frame.h"
#include "video/TextureView.h"
#include "video/Viewport.h"

namespace retroz::video {

// Uploads and draws the game, GUI or OSD. Requires a current desktop GL core context.
class Presenter {
public:
    explicit Presenter(bool initialize = true);
    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    bool ok() const { return program_ != 0; }
    TextureView texture() const { return image_; }
    static Frame read(TextureView texture);

    // The texture grows as needed and is reused across frames.
    void upload(const Frame& frame);
    void clear() { image_.width = image_.height = 0; }

    // Clears the drawable to black and draws the last uploaded frame or a filtered image.
    void draw(int drawableWidth, int drawableHeight, const Rect& viewport) const;
    void draw(int drawableWidth, int drawableHeight, const Rect& viewport, TextureView source,
              bool linear, unsigned quarterTurns = 0) const;
    // Blends the last uploaded frame into the image already drawn (the on-screen messages).
    void overlay(int drawableHeight, const Rect& viewport) const;

private:
    void drawQuad(int drawableHeight, const Rect& viewport, TextureView source, bool blend,
                  bool linear, unsigned quarterTurns = 0) const;

    unsigned program_ = 0;
    unsigned vao_ = 0;
    int uvScaleLocation_ = -1;
    int uvBoundsLocation_ = -1;
    int blendLocation_ = -1;
    int rotationLocation_ = -1;
    TextureView image_{};
};

} // namespace retroz::video
