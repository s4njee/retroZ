# Hardware-rendered cores

PlayStation, Nintendo 64, GameCube, Wii and Wii U cores draw with the graphics card (`RETRO_ENVIRONMENT_SET_HW_RENDER`). The hardware path is implemented in `src/video/HwRenderer` and `src/emu/Session`.

## A context of their own

The core gets its own OpenGL context, shared with retroZ's, rather than drawing in retroZ's context.

The plan allowed either: reset retroZ's GL state around the core, or give the core a shared context if resetting proved insufficient. retroZ uses the shared context from the start, because a reset can't work for every core. Cores such as GLideN64 (Mupen64Plus-Next) cache GL state between frames and assume nobody else touches it, while retroZ's video filters, GUI and messages change bindings, programs, blending and the clear color every frame. With two contexts neither side sees the other's state, so there is nothing to reset or restore. The test core in `tests/testcore/glcore.c` checks this: it relies on a clear color left from the previous frame, and the tests draw with filters in between.

Only textures are shared. The core's context is current whenever retroZ calls into the core (running a frame, reset, savestates, unload); retroZ's own context is current the rest of the time. Switching back, retroZ fences the core's work so the frame is complete before it is read.

## Frames

- The core draws into a framebuffer made in its context, with the depth and stencil buffers it asked for, as large as its largest frame. It grows if the core's geometry does.
- When the core presents a frame (`RETRO_HW_FRAME_BUFFER_VALID`), retroZ blits it into a texture of its own, flipping it when the core uses a bottom-left origin, so it matches software frames (top row first). A core that asks for a rotated picture (`RETRO_ENVIRONMENT_SET_ROTATION`) gets it turned in the same step, with a small shader instead of the blit; `Session` turns software frames as it converts them. Everything after that sees an upright picture and needs to know nothing about rotation.
- That texture goes through the same filters, scaling and GUI as any other frame. The GUI backdrop, snapshots, savestate pictures and `--hash` read it back from the GPU when they need it.

## Vulkan cores

On macOS and Windows a core can draw with Vulkan (`RETRO_HW_CONTEXT_VULKAN`, `src/video/VulkanCore`). retroZ offers it for Dolphin, as **RENDERER** in CONFIG → VIDEO → 3D. Cemu's core uses MoltenVK on macOS. The frontend renders its filters, shaders and GUI with OpenGL.

### Windows

- retroZ loads the system Vulkan loader and matches Vulkan to the adapter of its
  current OpenGL context by LUID. A hidden Win32 surface gives the core a
  presentation queue. The frontend checks the bridge before offering Vulkan,
  and Windows defaults to OpenGL.
- The core's image is copied into a Vulkan image backed by a shared Direct3D 11
  texture. A Win32 keyed mutex controls access across both APIs. Direct3D copies
  into a texture registered with WGL, and OpenGL takes a copy for the frontend.
  This keeps frame pixels on the GPU and allows the frontend to retain the
  last picture across pauses and duplicate frames.
- Client resizing keeps the core and its context alive. When a core changes
  picture resolution, each slot replaces its resources on its next use.

### macOS

- **The library:** macOS has no Vulkan of its own. retroZ loads [MoltenVK](https://github.com/KhronosGroup/MoltenVK), which runs Vulkan on Metal, from its own `Frameworks` folder or from Homebrew (`brew install molten-vk`). It isn't bundled. Without it, the RENDERER setting isn't shown and OpenGL is used. With it, Vulkan is the default. retroZ first makes a Vulkan device of its own to see that it works; if not, OpenGL is used as well. This is settled before the core loads, since Dolphin crashes when it is loaded again after its graphics failed to start.
- **The device:** the core makes its device through libretro's negotiation interface: version 2 (Dolphin) or version 1 (Cemu). A core that leaves the device to the frontend is refused. retroZ adds the extensions it needs and gives the core a `VK_EXT_headless_surface` surface, since Dolphin won't start without one.
- **The core's own search:** Cemu's core loads `libMoltenVK.dylib` and libusb by name, which macOS looks up in the program's search path. `CMakeLists.txt` gives retroZ the folders of `platform::vulkanLibraries()`, so that both use the same MoltenVK.
- **Presenting:** retroZ copies each image the core shows into an `IOSurface`, on the GPU. OpenGL sees the same memory as a rectangle texture. There are three of them in turn, one per libretro sync index.
- **Order:** a Metal command queue and OpenGL don't wait for each other by themselves. After the copy retroZ waits until Metal has scheduled it, and from there the system makes OpenGL's reads of that surface wait for it. `tests/hw_render_gl.cpp` checks this with a core that keeps the GPU busy before each frame and numbers its pictures.
- **Which way up:** Vulkan's pictures start at the top, whatever the core says in `bottom_left_origin` (Dolphin always sets it).
- **A new size:** retroZ takes each picture at the size it has, and never resets the context while a game runs. A frontend may do that when the core's largest frame changes, but Dolphin then loses the console's graphics state and crashes. So with Vulkan, Dolphin's picture keeps its size until the game is loaded again, which the 3D tab's APPLY does in place.

**Speed:** measured with Metroid Prime (US) on an M1 Max, from one saved place on the first level, while the Mac was busy with other work. A frame has 16.7 ms.

| Settings | OpenGL | Vulkan |
|---|---|---|
| 1x, the core's defaults | 28 and 54 ms | 5.2 and 5.6 ms |
| 4x, the BALANCED preset | 37 ms | 7.2 to 7.7 ms in three runs of five; 16 and 37 ms when the Mac was busiest |
| 6x, the BEST preset | not measured | 6.2 to 11.5 ms in four runs |

Simple homebrew scenes took about as long with either, so the difference comes from how a real game uses Dolphin. OpenGL on macOS also can't prepare shaders in the background.

The [expansion backlog](../expansion-backlog.md#x13--vulkan-rendering) tracks a
Vulkan frontend for filters, presets and the GUI.

## Contexts and the window

The core's context belongs to the window, not to a display mode, so resizing and switching to or from fullscreen keep it: the core's `context_reset` runs once after loading and `context_destroy` once before unloading.

| Context the core asks for | Linux | Windows | macOS |
|---|---|---|---|
| OpenGL core profile (`OPENGL_CORE`) | Up to 4.6 | Up to 4.6 | 4.1 |
| OpenGL compatibility (`OPENGL`) | Up to 4.6 | Up to 4.6 | Unavailable with the frontend's core profile |
| Vulkan (`VULKAN`) | Pending | With Direct3D 11/WGL sharing | With MoltenVK |

`--headless` has no GL context, so hardware-rendered cores can't run there; a core with a software fallback uses it.
