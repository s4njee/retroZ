#pragma once

#include <cstdint>

union SDL_Event;
struct SDL_Window;

namespace retroz::platform {

// Delivers Windows power notifications through the window's SDL event queue.
class PowerEvents {
public:
    enum class Change { None, Suspend, Resume };

    explicit PowerEvents(SDL_Window* window);
    ~PowerEvents();
    PowerEvents(const PowerEvents&) = delete;
    PowerEvents& operator=(const PowerEvents&) = delete;

    Change change(const SDL_Event& event) const;

private:
    std::uint32_t eventType_ = 0;
#if defined(_WIN32)
    void* window_ = nullptr;
    void* notification_ = nullptr;
#endif
};

} // namespace retroz::platform
