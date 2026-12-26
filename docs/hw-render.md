# Hardware-rendered cores

PlayStation and Nintendo 64 cores draw with OpenGL (`RETRO_ENVIRONMENT_SET_HW_RENDER`). This is how retroZ runs them, implemented in `src/video/HwRenderer` and `src/emu/Session`.

## A context of their own

The core gets its own OpenGL context, shared with retroZ's, rather than drawing in retroZ's context.

The plan allowed either: reset retroZ's GL state around the core, or give the core a shared context if resetting proved insufficient. retroZ uses the shared context from the start, because a reset can't work for every core. Cores such as GLideN64 (Mupen64Plus-Next) cache GL state between frames and assume nobody else touches it, while retroZ's video filters, GUI and messages change bindings, programs, blending and the clear color every frame. With two contexts neither side sees the other's state, so there is nothing to reset or restore. The test core in `tests/testcore/glcore.c` checks this: it relies on a clear color left from the previous frame, and the tests draw with filters in between.

Only textures are shared. The core's context is current whenever retroZ calls into the core (running a frame, reset, savestates, unload); retroZ's own context is current the rest of the time. Switching back, retroZ fences the core's work so the frame is complete before it is read.

## Frames

- The core draws into a framebuffer made in its context, with the depth and stencil buffers it asked for, as large as its largest frame. It grows if the core's geometry does.
- When the core presents a frame (`RETRO_HW_FRAME_BUFFER_VALID`), retroZ blits it into a texture of its own, flipping it when the core uses a bottom-left origin, so it matches software frames (top row first). A core that asks for a rotated picture (`RETRO_ENVIRONMENT_SET_ROTATION`) gets it turned in the same step, with a small shader instead of the blit; `Session` turns software frames as it converts them. Everything after that sees an upright picture and needs to know nothing about rotation.
- That texture goes through the same filters, scaling and GUI as any other frame. The GUI backdrop, snapshots, savestate pictures and `--hash` read it back from the GPU when they need it.

## Contexts and the window

The core's context belongs to the window, not to a display mode, so resizing and switching to or from fullscreen keep it: the core's `context_reset` runs once after loading and `context_destroy` once before unloading.

| Context the core asks for | Linux, Windows | macOS |
|---|---|---|
| OpenGL core profile (`OPENGL_CORE`) | Up to 4.6 | 4.1 (all macOS offers) |
| OpenGL compatibility (`OPENGL`) | Up to 4.6 | Not available: a compatibility context can't share with the core profile |

`--headless` has no GL context, so hardware-rendered cores can't run there; a core with a software fallback uses it.
