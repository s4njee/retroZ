#include "video/VulkanPresenter.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>

namespace retroz::video {

VulkanPresenter::Image::Image() = default;
VulkanPresenter::Image::~Image() {
    if (texture) SDL_DestroyTexture(texture);
}

VulkanPresenter::VulkanPresenter(SDL_Window* window)
    : renderer_(SDL_CreateRenderer(window, "vulkan")) {}

VulkanPresenter::~VulkanPresenter() {
    if (!renderer_) return;
    // SDL destroys all textures with their renderer.
    for (auto& image : layers_) image.texture = nullptr;
    SDL_DestroyRenderer(renderer_);
}

bool VulkanPresenter::clear() const {
    return SDL_SetRenderDrawColor(renderer_, 0, 0, 0, 255) && SDL_RenderClear(renderer_);
}

bool VulkanPresenter::vsync(bool enabled) const {
    return SDL_SetRenderVSync(renderer_, enabled ? 1 : 0);
}

bool VulkanPresenter::present() const { return SDL_RenderPresent(renderer_); }

Frame VulkanPresenter::read(const Rect* area) const {
    const SDL_Rect rect = area ? SDL_Rect{area->x, area->y, area->width, area->height} : SDL_Rect{};
    const auto destroy = [](SDL_Surface* surface) { SDL_DestroySurface(surface); };
    const std::unique_ptr<SDL_Surface, decltype(destroy)> surface(
        SDL_RenderReadPixels(renderer_, area ? &rect : nullptr), destroy);
    if (!surface) return {};
    const std::unique_ptr<SDL_Surface, decltype(destroy)> argb(
        SDL_ConvertSurface(surface.get(), SDL_PIXELFORMAT_ARGB8888), destroy);
    if (!argb) return {};
    Frame out;
    out.width = static_cast<unsigned>(argb->w);
    out.height = static_cast<unsigned>(argb->h);
    out.pixels.resize(static_cast<std::size_t>(out.width) * out.height);
    const auto* pixels = static_cast<const std::uint8_t*>(argb->pixels);
    for (unsigned y = 0; y < out.height; ++y) {
        const auto row = std::size_t{y} * out.width;
        std::memcpy(out.pixels.data() + row,
                    pixels + std::size_t{y} * static_cast<unsigned>(argb->pitch),
                    std::size_t{out.width} * sizeof(std::uint32_t));
    }
    return out;
}

bool VulkanPresenter::fit(Image& image, int width, int height, std::uint32_t format,
                          std::uint32_t colorSpace) {
    if (width <= 0 || height <= 0) return false;
    if (image.texture && image.width == width && image.height == height && image.format == format &&
        image.colorSpace == colorSpace) {
        return true;
    }
    if (image.texture) SDL_DestroyTexture(image.texture);
    const auto props = SDL_CreateProperties();
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, format);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_COLORSPACE_NUMBER, colorSpace);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, width);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, height);
    SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER,
                          SDL_TEXTUREACCESS_STREAMING);
    image.texture = SDL_CreateTextureWithProperties(renderer_, props);
    SDL_DestroyProperties(props);
    image.width = width;
    image.height = height;
    image.format = format;
    image.colorSpace = colorSpace;
    return image.texture != nullptr;
}

bool VulkanPresenter::upload(Layer layer, const Frame& frame) {
    auto& image = layers_[static_cast<std::size_t>(layer)];
    if (frame.pixels.empty()) return false;
    return fit(image, static_cast<int>(frame.width), static_cast<int>(frame.height),
               SDL_PIXELFORMAT_ARGB8888, SDL_COLORSPACE_SRGB) &&
           SDL_UpdateTexture(image.texture, nullptr, frame.pixels.data(), image.width * 4);
}

bool VulkanPresenter::draw(Layer layer, const Rect& rect, bool blend, bool linear,
                           unsigned quarterTurns) const {
    return draw(layers_[static_cast<std::size_t>(layer)], rect, blend, linear, quarterTurns);
}

bool VulkanPresenter::draw(const Image& image, const Rect& rect, bool blend, bool linear,
                           unsigned quarterTurns) const {
    if (!image.texture || rect.width <= 0 || rect.height <= 0) return true;
    SDL_SetTextureBlendMode(image.texture, blend ? SDL_BLENDMODE_BLEND : SDL_BLENDMODE_NONE);
    SDL_SetTextureScaleMode(image.texture, linear ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
    SDL_FRect area{static_cast<float>(rect.x), static_cast<float>(rect.y),
                   static_cast<float>(rect.width), static_cast<float>(rect.height)};
    if ((quarterTurns & 1u) != 0) {
        const float delta = (area.w - area.h) / 2.0f;
        area.x += delta;
        area.y -= delta;
        std::swap(area.w, area.h);
    }
    return quarterTurns == 0
               ? SDL_RenderTexture(renderer_, image.texture, nullptr, &area)
               : SDL_RenderTextureRotated(renderer_, image.texture, nullptr, &area,
                                          -90.0 * quarterTurns, nullptr, SDL_FLIP_NONE);
}

bool VulkanPresenter::uploadVideo(Image& image, int width, int height, const std::uint8_t* y,
                                  const std::uint8_t* u, const std::uint8_t* v, bool fullRange,
                                  bool bt709) {
    const auto space = bt709
                           ? (fullRange ? SDL_COLORSPACE_BT709_FULL : SDL_COLORSPACE_BT709_LIMITED)
                           : (fullRange ? SDL_COLORSPACE_BT601_FULL : SDL_COLORSPACE_BT601_LIMITED);
    const int chromaPitch = (width + 1) / 2;
    return fit(image, width, height, SDL_PIXELFORMAT_IYUV, space) &&
           SDL_UpdateYUVTexture(image.texture, nullptr, y, width, u, chromaPitch, v, chromaPitch);
}

bool VulkanPresenter::drawVideo(const Image& image, const Rect& rect) const {
    return draw(image, rect, false, true, 0);
}

} // namespace retroz::video
