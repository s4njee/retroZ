// Draws video: pictures of separate Y, U and V planes, converted by the graphics card.
#pragma once

#include "video/Viewport.h"

#include <array>
#include <cstdint>

namespace retroz::video {

// Three textures that hold one picture. Move-only; needs the GL context it was filled in.
class PlanarImage {
public:
    PlanarImage() = default;
    ~PlanarImage();
    PlanarImage(PlanarImage&& other) noexcept;
    PlanarImage& operator=(PlanarImage&& other) noexcept;

    // Planes of 8 bits without gaps between rows; U and V have half the size, rounded up.
    struct Source {
        int width = 0, height = 0;
        std::array<const std::uint8_t*, 3> planes{};
        bool fullRange = false, bt709 = false;
    };
    void upload(const Source& source);

private:
    friend class PlanarPresenter;
    std::array<unsigned, 3> textures_{};
    int width_ = 0, height_ = 0;
    bool fullRange_ = false, bt709_ = false;
};

class PlanarPresenter {
public:
    PlanarPresenter();
    ~PlanarPresenter();
    PlanarPresenter(const PlanarPresenter&) = delete;
    PlanarPresenter& operator=(const PlanarPresenter&) = delete;

    // Fills `viewport` with the picture, over what is there.
    void draw(int drawableHeight, const Rect& viewport, const PlanarImage& image) const;

private:
    unsigned program_ = 0;
    unsigned vao_ = 0;
    int stepLocation_ = -1, tapsLocation_ = -1, rangeLocation_ = -1, colorsLocation_ = -1;
};

} // namespace retroz::video
