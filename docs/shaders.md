# RetroArch shader presets

Open **CONFIG → VIDEO → SHADER → LOAD PRESET** and choose a `.slangp` file. Enter opens the
selected directory or preset, and Esc returns to the SHADER tab. The first time you browse,
retroZ copies the bundled **Starter Pack** into `shaders/` under your user data directory.
CRT-Royale and ScaleFX are marked **HEAVY**. If games slow down with either, try the LCD grid
or a smaller window. The existing FPS counter (the SHOW FPS hotkey) displays the actual and
target rates. Attribution and licenses are next to the bundled presets.

For handheld games, including Game Gear, the first browse starts in the Starter Pack's
handheld folder, where the LCD grid preset is available.

You can also browse to a RetroArch shader collection. Keep its directory tree together,
since a preset can reference other presets, passes, includes and textures by relative path.
A Slang preset replaces the ZSNES filter. CLEAR removes it, and selecting a built-in filter
also turns it off. If a preset can't be loaded, play continues without it. The message line
shows the first line of the error and `retroz.log` has the full diagnostic.

Select a parameter and move its slider or use Left/Right to adjust it. DEFAULT restores that
parameter's shader default. SAVE CHANGES writes a small `.slangp` in `shaders/tuned/` with a
`#reference` to the source preset and the changed values. retroZ reapplies it when you load
that source preset again. The selected preset is remembered globally. Per-system and per-game
selections are pending the Q4 settings work.

When FILTERED GUI is on, the paused picture behind the GUI uses the same shader output.
Menus and text are not sent through the preset. Simply staying paused does not advance the
shader's history.

## Installing the optional runtime

The Linux release AppImage is configured to include librashader. In an unpackaged build,
install the [librashader 0.12.0 OpenGL and Vulkan runtimes](https://github.com/SnowflakePowered/librashader/releases/tag/librashader-v0.12.0)
matching retroZ's architecture:

| Platform | Library file |
| --- | --- |
| Linux | `librashader.so` |
| Windows | `librashader.dll` |
| macOS | `librashader.dylib` |

Place the file in the user data directory's `shaders/` folder or next to the executable
(on a Mac app bundle, use the user folder or Contents/Frameworks). Linux also searches the
normal system library path. Use the **optimized** macOS/Windows distribution, not a standalone
CLI. The [data directory table](../README.md#files-and-folders) lists the defaults.

Linux source builds can run `tools/build-shader-runtime.sh /path/to/output` to produce the
shared library from a pinned source release. The regular retroZ build does not need Rust.
For an AppImage, build the runtime inside Ubuntu 22.04 with `WITH_SHADER_RUNTIME=1` on
`packaging/linux/build-in-container.sh`, or pass a compatible prebuilt file with
`RETROZ_SHADER_RUNTIME` to the AppImage builder. The macOS build script can bundle a
matching dylib through the same environment variable. For a Universal app, pass a Universal
dylib, made by combining the matching arm64 and x86_64 files with `lipo`.

### Vulkan

With `--renderer vulkan`, retroZ uses librashader's Vulkan runtime on the window's
device. `tools/build-shader-runtime.sh` builds both runtimes into the same library.
Existing presets and tuned overlays work with either backend. If the installed
library lacks the selected runtime, retroZ reports the reason and draws the original
frame. Use `--renderer opengl` to start with the OpenGL backend.
