# Hardware-rendered cores

Hardware-rendering cores use OpenGL or Vulkan through libretro's `RETRO_ENVIRONMENT_SET_HW_RENDER`.
retroZ can present either kind of core with its OpenGL or Vulkan window renderer.

## A context of their own

The core gets its own OpenGL context, shared with retroZ's, rather than drawing in retroZ's context.

The plan allowed either: reset retroZ's GL state around the core, or give the core a shared context if resetting proved insufficient. retroZ uses the shared context from the start, because a reset can't work for every core. Cores such as GLideN64 (Mupen64Plus-Next) cache GL state between frames and assume nobody else touches it, while retroZ's video filters, GUI and messages change bindings, programs, blending and the clear color every frame. With two contexts neither side sees the other's state, so there is nothing to reset or restore. The test core in `tests/testcore/glcore.c` checks this: it relies on a clear color left from the previous frame, and the tests draw with filters in between.

Only textures are shared. The core's context is current whenever retroZ calls into the core (running a frame, reset, savestates, unload); retroZ's own context is current the rest of the time. Switching back, retroZ fences the core's work so the frame is complete before it is read.

## Frames

- The core draws into a framebuffer made in its context, with the depth and stencil buffers it asked for, as large as its largest frame. It grows if the core's geometry does.
- When the core presents a frame (`RETRO_HW_FRAME_BUFFER_VALID`), retroZ blits it into a texture of its own, flipping it when the core uses a bottom-left origin, so it matches software frames (top row first). A core that asks for a rotated picture (`RETRO_ENVIRONMENT_SET_ROTATION`) gets it turned in the same step, with a small shader instead of the blit; `Session` turns software frames as it converts them. Everything after that sees an upright picture and needs to know nothing about rotation.
- That texture goes through the same filters, scaling and GUI as any other frame. The GUI backdrop, snapshots, savestate pictures and `--hash` read it back from the GPU when they need it.

## Vulkan cores

Cores with a Vulkan renderer, including Mupen64Plus-Next, Dolphin and Cemu, use the
libretro Vulkan negotiation interface. Choose **ParaLLEl-RDP** as the **RDP Plugin** in
**CONFIG → CORE OPTS**, then reload the game when prompted. This choice requires a core
build with ParaLLEl-RDP compiled in and a working Vulkan driver. The bundled Linux
ARM64 source build includes it. GLideN64 remains Mupen64Plus-Next's default. Dolphin
has a separate **RENDERER** setting in **CONFIG → VIDEO → 3D**.

### Windows

- retroZ loads the system Vulkan loader and matches Vulkan to the adapter of its
  current OpenGL context by LUID. A hidden Win32 surface gives the core a
  presentation queue. The frontend checks the bridge first. Where the
  driver can't share images, frames are copied through memory, as on Linux.
- The core's image is copied into a Vulkan image backed by a shared Direct3D 11
  texture. A Win32 keyed mutex controls access across both APIs. Direct3D copies
  into a texture registered with WGL, and OpenGL takes a copy for the frontend.
  This keeps frame pixels on the GPU and allows the frontend to retain the
  last picture across pauses and duplicate frames.
- Client resizing keeps the core and its context alive. When a core changes
  picture resolution, each slot replaces its resources on its next use.

### macOS

- **The library:** macOS has no Vulkan of its own. retroZ loads [MoltenVK](https://github.com/KhronosGroup/MoltenVK), which runs Vulkan on Metal, from its own `Frameworks` folder or from Homebrew (`brew install molten-vk`). It isn't bundled. Without it, the RENDERER setting isn't shown and OpenGL is used. With it, Vulkan is the default for Dolphin where supported. retroZ probes the available Vulkan graphics device before loading a core so a core with an OpenGL fallback can use it if needed.
- **The device:** the core makes its device through libretro's negotiation interface: version 2 (Dolphin) or version 1 (Cemu). retroZ adds the extensions it needs. On macOS it supplies a `VK_EXT_headless_surface` surface for
cores such as Dolphin. Linux and Windows pass a null surface for offscreen rendering.
- **The core's own search:** Cemu's core loads `libMoltenVK.dylib` and libusb by name, which macOS looks up in the program's search path. `CMakeLists.txt` gives retroZ the folders of `platform::vulkanLibraries()`, so that both use the same MoltenVK.
- **Presenting:** On macOS, retroZ copies the image into an `IOSurface` on the GPU and
  OpenGL views it as a rectangle texture. Linux and Windows stage a BGRA copy through
  host-visible Vulkan memory and upload it to a rectangle texture. Both paths use
  three slots, one per libretro sync index.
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

## Vulkan window renderer

Start with `retroz --renderer vulkan` or set `vulkan_presenter = 1` under `[video]` in
`retroz.cfg`. The default is OpenGL. `--renderer opengl` overrides the saved setting.
If Vulkan cannot initialize the window and postprocessor, retroZ starts with OpenGL.

The Vulkan renderer presents the game, classic GUI, library, and overlays through the
SDL Vulkan swapchain. Built-in filters run as Vulkan compute passes from the same
shader sources as OpenGL. The Slang runtime executes its Vulkan passes on the same
device. Filtered frames pass through CPU staging, so the backdrop, video dumps, and
window presentation can use the same top-down pixels. The hidden OpenGL context is
used by hardware cores through the existing frame bridge. Software cores can run
when that context is unavailable.

The Linux CI smoke job selects Mesa lavapipe and runs the filter, scaling, rotation,
and GUI and library golden-image tests through Vulkan. The OpenGL tests run separately.
On macOS, the same Vulkan tests can run with a local MoltenVK installation.

## Contexts and the window

The core's context belongs to the window, not to a display mode, so resizing and switching to or from fullscreen keep it: the core's `context_reset` runs once after loading and `context_destroy` once before unloading.

| Context the core asks for | Linux | Windows | macOS |
|---|---|---|---|
| OpenGL core profile (`OPENGL_CORE`) | Up to 4.6 | Up to 4.6 | 4.1 (all macOS offers) |
| OpenGL compatibility (`OPENGL`) | Up to 4.6 | Up to 4.6 | Not available: a compatibility context can't share with the core profile |
| Vulkan (`VULKAN`) | With a Vulkan loader and compatible driver | The same, through Direct3D 11/WGL sharing where available | With MoltenVK installed |

`--headless` has no GL context, so hardware-rendered cores can't run there; a core with a software fallback uses it.
