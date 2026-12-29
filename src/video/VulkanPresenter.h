#pragma once

#include "video/Frame.h"
#include "video/Viewport.h"

#include <array>
#include <cstdint>
#include <memory>

struct SDL_Renderer;
struct SDL_Texture;
struct SDL_Window;

namespace retroz::video {

// SDL's Vulkan swap chain and 2D passes. The window renderer uses distinct textures for
// the game, classic canvas and overlays so changing one layer leaves the others alone.
class VulkanPresenter {
public:
    enum class Layer { Game, Gui, Chrome, Osd, Library, Count };
    struct Image {
        Image();
        ~Image();
        Image(const Image&) = delete;
        Image& operator=(const Image&) = delete;
        SDL_Texture* texture = nullptr;
        int width = 0, height = 0;
        std::uint32_t format = 0;
        std::uint32_t colorSpace = 0;
    };

    explicit VulkanPresenter(SDL_Window* window);
    ~VulkanPresenter();
    VulkanPresenter(const VulkanPresenter&) = delete;
    VulkanPresenter& operator=(const VulkanPresenter&) = delete;

    bool ok() const { return renderer_ != nullptr; }
    bool clear() const;
    bool vsync(bool enabled) const;
    bool present() const;
    Frame read(const Rect* area = nullptr) const;

    bool upload(Layer layer, const Frame& frame);
    bool draw(Layer layer, const Rect& rect, bool blend = false, bool linear = false,
              unsigned quarterTurns = 0) const;
    bool uploadVideo(Image& image, int width, int height, const std::uint8_t* y,
                     const std::uint8_t* u, const std::uint8_t* v, bool fullRange, bool bt709);
    bool drawVideo(const Image& image, const Rect& rect) const;
    SDL_Renderer* renderer() const { return renderer_; }

private:
    bool fit(Image& image, int width, int height, std::uint32_t format, std::uint32_t colorSpace);
    bool draw(const Image& image, const Rect& rect, bool blend, bool linear,
              unsigned quarterTurns) const;

    SDL_Renderer* renderer_ = nullptr;
    std::array<Image, static_cast<std::size_t>(Layer::Count)> layers_{};
};

} // namespace retroz::video
