// The hidden window and GL context the OpenGL tests run in (made in video_filters_gl.cpp's
// main()).
#pragma once

#include <SDL3/SDL_video.h>

namespace retroz::test {
extern SDL_Window* gGlWindow;
extern SDL_GLContext gGlContext;
} // namespace retroz::test
