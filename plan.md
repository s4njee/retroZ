# retroZ — Project Plan

> A cross-platform libretro frontend with a game library and Classic menus based on ZSNES 1.51.

---

## 1. Vision

Launch retroZ to browse games by console, find favourites and resume recently played games. The
library draws from its saved index and can show media found by Skyscraper. Open a game directly
with `retroz game.sfc`, or with the file manager on a system where retroZ is registered, to start
without waiting for a library scan.

Press **Esc** during play for the pause menu, which offers the **Classic menus** and a return to the
library. Classic mode keeps the blue windows, bitmap font, snow and menu behaviour of ZSNES 1.51.
Emulation is done by libretro cores loaded at runtime. The [systems and cores table](README.md#systems-and-cores)
describes which systems are available and how to install their cores or standalone emulators.

### 1.1 Goals

- **A library for the player's games.** Browse the saved index on launch and add game folders in the app.
- **Classic menus.** Preserve the ZSNES look, controls and hotkeys through the existing golden-image tests.
- **Direct game launch.** Choose the core automatically when opening a game file.
- **Cross-platform.** CI builds and tests Linux, Windows and macOS. Release platforms and their
  supported systems are confirmed by the [shipping backlog](backlog.md).

### 1.2 Non-goals (for v1.0)

- Netplay, input movies, run-ahead, RetroAchievements and any additional systems are outside
  the 1.0 release criteria. Some development builds already include netplay and movies.
- The full side-by-side Classic-menu fidelity audit follows 1.0. The current Classic-menu
  golden-image tests remain part of CI.
- Mobile, console or web ports.
- Bundling copyrighted BIOS files or ROMs.

### 1.3 Reference target

- **ZSNES 1.51** (the last official release) is the reference for look and behavior.
- Its GPLv2 source and real screenshots captured from it are the ground truth.
- Where ZSNES had no equivalent (PSX BIOS settings, N64 analog input, core options, disc swapping), new screens are designed *in the ZSNES visual language*, as if ZSNES had them.

---

## 2. Technology Stack

| Layer | Choice | Notes |
|---|---|---|
| Language | C++20 | Talks directly to the C libretro API. |
| Build | CMake ≥ 3.25 with `CMakePresets.json` | One preset per OS and compiler. |
| Dependencies | Installed packages or CMake `FetchContent`, plus vendored headers | SDL3 uses an installed copy if present, otherwise a pinned release is downloaded. glad, libretro.h and doctest are vendored in `third_party/`. (Decided in M0 instead of vcpkg: fewer moving parts in CI. Revisit if the dependency list grows.) |
| Platform layer | SDL3 | Window, GL context, input, gamepads, audio, high-DPI, drag-and-drop, preferences path. |
| Graphics | OpenGL 3.3 core profile (macOS: 4.1 core) via glad | Hardware-rendered cores (PSX, N64) require GL. Vulkan via MoltenVK is a post-1.0 option. |
| Audio | SDL3 `SDL_AudioStream` | Handles resampling. retroZ adds dynamic rate control. |
| Archives | miniz (vendored) | `.zip` ROM loading. `.7z` came later, with the LZMA SDK (SX2.2 in [expansion-backlog.md](expansion-backlog.md)). |
| Config | INI (`inih` or a small in-house parser) | Same spirit as ZSNES's flat config files. |
| Tests | doctest | Unit and integration tests, plus GUI golden-image tests. |
| CI | GitHub Actions | Linux (GCC + Clang), Windows (MSVC), macOS (arm64 + x86_64). |
| Cores | libretro `.so` / `.dll` / `.dylib` | Loaded at runtime. Sourced from the libretro buildbot first, built from source in CI later. |

### 2.1 Default cores

| System | Default core | Alternate | Render path | BIOS |
|---|---|---|---|---|
| NES | Mesen | FCEUmm | Software | Optional (FDS) |
| SNES | Snes9x | bsnes | Software | None (optional for some special-chip games) |
| GB / GBC | Gambatte | SameBoy | Software | Optional |
| GBA | mGBA | — | Software | Optional (HLE BIOS built in) |
| PSX | SwanStation | Beetle PSX HW | Software or GL | **Required** (`scph5501.bin` etc.) |
| N64 | Mupen64Plus-Next | ParaLLEl-N64 | GL (GLideN64) | None |

---

## 3. Architecture

```
┌────────────────────────────────────────────────────────────────┐
│ app/        main(), CLI, lifecycle state machine               │
│             Boot → NoGameGUI ⇄ Running ⇄ PausedGUI → Shutdown  │
├──────────────┬──────────────┬──────────────┬───────────────────┤
│ gui/ (zgui)  │ video/       │ audio/       │ input/            │
│ 256×224 fb,  │ GL presenter,│ SDL stream,  │ SDL kb/mouse/pad, │
│ palette,font,│ pixel conv,  │ dynamic rate │ RetroPad mapping, │
│ widgets,     │ filters,     │ control      │ hotkeys           │
│ screens      │ HW render FBO│              │                   │
├──────────────┴──────────────┴──────────────┴───────────────────┤
│ emu/        Session: game load, SRAM, savestates, cheats,      │
│             disk control, core options, frame timing           │
├────────────────────────────────────────────────────────────────┤
│ libretro/   CoreHost: dlopen, symbol binding, environment      │
│             handler, callbacks, HW render negotiation          │
├────────────────────────────────────────────────────────────────┤
│ systems/    System registry: extensions, header sniffing,      │
│             core preference list, BIOS manifest                │
├────────────────────────────────────────────────────────────────┤
│ config/     INI load/save, defaults, per-system/per-game       │
├────────────────────────────────────────────────────────────────┤
│ platform/   Paths, dynlib loading, bundle layout, OS quirks    │
└────────────────────────────────────────────────────────────────┘
```

### 3.1 Key design decisions

1. **The GUI is software-rendered into a 256×224 framebuffer**, exactly like ZSNES. It is never drawn with a UI toolkit. The framebuffer is uploaded as a texture and scaled nearest-neighbor, so every GUI pixel is under our control and can be compared against reference images.
2. **Only one libretro core is loaded at a time.** Changing systems unloads the old core completely. Cores keep global state, so hot-swapping several at once isn't safe.
3. **Hardware-rendered cores render into a frontend-owned FBO.** retroZ saves and restores its own GL state around `retro_run()` and never assumes the core left the state clean.
4. **There is a single platform seam.** Everything OS-specific (paths, library extensions, bundle layout, JIT entitlements) lives in `platform/`. Nothing else uses `#ifdef _WIN32` / `__APPLE__`.
5. **The core loop is deterministic and headless-capable.** `--headless --frames N --hash` runs a core without a window, so CI can do integration testing.

### 3.2 Repository layout

```
retroZ/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/                      # Dependencies.cmake, CompilerWarnings.cmake
├── LICENSE                     # GPLv2-or-later (see §8)
├── plan.md
├── docs/
│   ├── zsnes-reference/        # Reference screenshots and notes from ZSNES 1.51
│   └── architecture.md
├── cores/
│   └── dolphin/                # Dolphin's source (a submodule), its pin and UPDATING.md (M12)
├── assets/
│   ├── font/                   # ZSNES GUI font (extracted, provenance documented)
│   ├── palette/
│   └── cursor/
├── src/
│   ├── app/  platform/  libretro/  emu/  systems/  util/
│   ├── video/  audio/  input/  config/
│   └── gui/
│       ├── core/               # framebuffer, palette, font, draw primitives
│       ├── widgets/            # window, button, checkbox, slider, list, textbox, menu
│       └── screens/            # load, config/*, cheat, misc/*, about
├── shaders/                    # 2xSaI, Super Eagle, hq2x, scanlines, ...
├── tests/
│   ├── unit/  integration/
│   └── golden/                 # Reference PNGs for GUI snapshot tests
├── third_party/libretro/       # libretro.h (vendored)
└── tools/
    ├── fetch-cores.py          # Download pinned cores from the buildbot
    └── extract-zsnes-font.py
```

---

## 4. Conventions

### 4.1 IDs

- **Milestone:** `M<n>`
- **Epic:** `E<milestone>.<n>`, e.g. `E1.2`
- **User story:** `S<milestone>.<epic>.<n>`, e.g. `S1.2.3`

### 4.2 Personas

- **Player:** someone who wants to double-click a ROM and play, and who remembers ZSNES.
- **Developer:** someone working on retroZ.
- **Packager:** someone producing release builds for each OS.

### 4.3 Definition of Done (applies to every story)

- [ ] Builds without warnings (`-Wall -Wextra` / `/W4`) on all CI targets.
- [ ] All existing tests pass. New logic has unit tests where practical.
- [ ] GUI changes have an updated or new golden image (see §7).
- [ ] No new platform `#ifdef` outside `platform/`.
- [ ] Config keys added in this story have defaults and are documented in `docs/config.md`.
- [ ] Manually verified on at least one OS. Stories touching platform code are verified on every affected OS.

### 4.4 Sizing

Epics are sized **S** (≤ 3 days), **M** (≤ 2 weeks) or **L** (≤ 1 month) of focused solo work. These are rough estimates for ordering, not commitments.

---

## 5. Milestones Overview

| # | Milestone | Outcome | Size |
|---|---|---|---|
| M0 | Foundation | Empty SDL3 window builds and runs on all three OSes in CI. | S |
| M1 | First Light (SNES) | `retroz game.sfc` plays a SNES game with video, audio, input and saves. | M |
| M2 | ZSNES GUI Engine | 256×224 GUI renderer with the ZSNES font, palette, widgets and cursor; Esc overlay. | L |
| M3 | ZSNES Menus & File Loader | All ZSNES menus and the Load dialog work; no-ROM startup lands in the loader. | L |
| M4 | Multi-System (2D) | NES, GB, GBC and GBA work through the same flow; automatic system detection. | M |
| M5 | Savestates, Hotkeys & Messages | ZSNES-style state slots, hotkeys, on-screen messages, fast-forward, cheats. | M |
| M6 | Video Filters & Display | ZSNES filter set as shaders, scaling and aspect modes, fullscreen. | M |
| M7 | Hardware-Rendered Systems | PSX and N64 with GL rendering, BIOS handling, discs, analog input, rumble. | L |
| M8 | Packaging & Release | Signed and notarized macOS app, Windows build, Linux AppImage, bundled cores. | M |
| M9 | Robustness & Documentation (v1.0) | Save safety, performance, user and contributor documentation. The full Classic-menu fidelity audit follows 1.0. | M |
| M10 | Nintendo DS | melonDS DS bundled; both screens, mouse as the touchscreen, optional BIOS, cheats. | M |

Dependencies: M0 → M1 → M2 → M3. Once M1 is done, M4, M5 and M6 can proceed in parallel with M2 and M3, but their UI stories need M3. M7 needs M1, and needs M6's video pipeline for compositing. M8 can start after M1 for CI artifacts, but finishes after M7.

---

## M0 — Foundation

**Exit criteria:** `main` builds on Linux, Windows and macOS (arm64 and x86_64) in CI; running the binary opens a black 768×672 window that closes cleanly.

### E0.1 Build system & dependencies (S)

**S0.1.1** As a developer, I want a CMake project with presets per platform so that every OS builds with one command.
- [ ] `cmake --preset <os>-debug && cmake --build --preset <os>-debug` works on Linux, Windows and macOS.
- [ ] Release and debug presets exist for each OS.
- [ ] `compile_commands.json` is generated for tooling.

**S0.1.2** As a developer, I want dependencies pinned so that builds are reproducible.
- [x] SDL3 is pinned to a release tag (`RETROZ_SDL3_TAG`) and used from the system when available. glad, libretro.h and doctest are vendored with provenance in `third_party/README.md`.
- [x] A clean machine with only a compiler, CMake, Ninja and git can build the project.
- [x] Zip support uses vendored miniz (M1). An INI parser is added in M3.

**S0.1.3** As a developer, I want `libretro.h` vendored so that the core API version is fixed.
- [ ] `third_party/libretro/libretro.h` is committed, and its upstream commit hash is recorded in a README.

### E0.2 Continuous integration (S)

**S0.2.1** As a developer, I want every push built and tested on all platforms so that cross-platform breakage is caught at the commit that caused it.
- [ ] A GitHub Actions matrix covers ubuntu (GCC, Clang), windows (MSVC) and macOS (arm64, x86_64).
- [ ] The test suite runs on every target.
- [ ] Build artifacts (the binary) are uploaded per target.
- [ ] A failing job blocks merges to `main`.

**S0.2.2** As a developer, I want formatting and static checks enforced so that the codebase stays consistent.
- [ ] A `.clang-format` file exists, and a CI job fails on unformatted code.
- [ ] clang-tidy runs with a baseline config. Warnings are reported, and the job fails on new errors.

### E0.3 Application skeleton (S)

**S0.3.1** As a player, I want the app to open a window so that I know it runs.
- [ ] SDL3 initializes video, audio and gamepad, and creates a GL 3.3 core context (4.1 core on macOS).
- [ ] The window is titled `retroZ` and is 768×672 by default (3× of 256×224).
- [ ] Closing the window or pressing Alt+F4 / Cmd+Q exits with code 0 and no leaks under ASan.

**S0.3.2** As a developer, I want a logging facility so that I can diagnose problems in the field.
- [ ] Log levels are debug, info, warn and error. Output goes to stderr and to `retroz.log` in the user data directory.
- [ ] `--verbose` enables debug level.

**S0.3.3** As a developer, I want a `platform/` module so that OS differences stay in one place.
- [ ] It provides the user data directory (`SDL_GetPrefPath`), the executable directory, the dynamic library extension, and a cores search path list.
- [ ] Unit tests cover path joining and extension logic.

---

## M1 — First Light (SNES)

**Exit criteria:** `retroz path/to/game.sfc` boots straight into the game with Snes9x. Video, audio and keyboard/gamepad input work, and timing is correct. Battery saves persist across runs.

### E1.1 Core host (M)

**S1.1.1** As a developer, I want to load a libretro core from a path and bind all API symbols so that any core can be hosted.
- [x] Every `retro_*` function in the vendored header is resolved. A missing required symbol produces a clear error naming the symbol.
- [x] `retro_api_version()` is checked against `RETRO_API_VERSION`.
- [x] Unloading calls `retro_unload_game` and `retro_deinit`, then closes the library. Running load → unload → load in one process works.

**S1.1.2** As a developer, I want an environment callback handler so that cores can query and configure the frontend.
- [x] Handled at minimum: `SET_PIXEL_FORMAT`, `GET_SYSTEM_DIRECTORY`, `GET_SAVE_DIRECTORY`, `GET_LOG_INTERFACE`, `GET_VARIABLE`, `SET_VARIABLES`, `SET_CORE_OPTIONS(_V2)`, `GET_VARIABLE_UPDATE`, `SET_INPUT_DESCRIPTORS`, `SET_CONTROLLER_INFO`, `SET_GEOMETRY`, `SET_SYSTEM_AV_INFO`, `GET_CAN_DUPE`, `SET_MESSAGE(_EXT)`, `GET_LANGUAGE`, `GET_AUDIO_VIDEO_ENABLE`, `GET_FASTFORWARDING`, `SET_SUPPORT_NO_GAME`.
- [x] Unhandled calls return `false` and are logged once each at debug level.
- [x] Core log output goes to the retroZ log with a `[core]` prefix.

**S1.1.3** As a developer, I want game loading to respect `need_fullpath` and `valid_extensions` so that each core gets content the way it expects.
- [x] If `need_fullpath` is false, the ROM is read into memory and passed as `data`/`size`. If true, only the path is passed.
- [x] Mismatched extensions are rejected with a clear message before `retro_load_game` is called.

### E1.2 Video output (M)

**S1.2.1** As a player, I want to see the game so that I can play it.
- [x] All three pixel formats (`0RGB1555`, `RGB565`, `XRGB8888`) are converted or uploaded correctly. Verified with a test pattern for each.
- [x] Pitch other than `width × bpp` is handled.
- [x] Dupe frames (`data == NULL`) re-present the last frame.
- [x] Geometry changes mid-game, such as SNES 256→512 hi-res, are handled without stretching artifacts.

**S1.2.2** As a player, I want the image scaled crisply so that it looks like ZSNES.
- [x] The default is nearest-neighbor, preserving the core's aspect ratio.
- [x] Resizing the window letterboxes or pillarboxes correctly.
- [ ] High-DPI displays (Retina, Windows scaling) render at physical pixel resolution with no blurring.

### E1.3 Audio output (M)

**S1.3.1** As a player, I want game audio so that the game sounds right.
- [x] Both `audio_sample` and `audio_sample_batch` feed one SDL audio stream.
- [x] Input is resampled from the core's reported rate (e.g. 32040 Hz) to the device rate.
- [ ] No audible crackle in 10 minutes of play on any CI-supported OS (manual check).

**S1.3.2** As a player, I want audio and video in sync with no drift so that long sessions stay smooth.
- [x] Dynamic rate control adjusts the resample ratio by at most ±0.5% based on how full the buffer is.
- [ ] After 30 minutes, audio latency stays within ±20 ms of its target (logged metric).
- [ ] Audio output latency is configurable (default 64 ms).

### E1.4 Input (M)

**S1.4.1** As a player, I want keyboard controls with ZSNES's default layout so that it feels familiar.
- [x] Player 1 keyboard defaults match ZSNES 1.51 (checked against `input.psr`; documented in `docs/zsnes-reference/input.md`).
- [x] `input_poll` and `input_state` report the RetroPad joypad state, including the `RETRO_DEVICE_ID_JOYPAD_MASK` bitmask query.

**S1.4.2** As a player, I want gamepads to work automatically so that I don't have to configure anything.
- [x] SDL3 gamepads map to RetroPad by position (south face button = B, east = A, and so on).
- [ ] Hot-plugging a controller mid-game works.
- [x] At least 2 players are supported in M1; the input model allows 4.

### E1.5 Main loop & timing (S)

**S1.5.1** As a player, I want the game to run at its correct speed so that music and gameplay timing are right.
- [x] The loop is paced to the core's `fps`. Measured over 60 seconds, the actual rate is within 0.1% of the target. (Snes9x, 65 s: 60.099 fps vs 60.0988 NTSC; 50.007 vs 50.0070 PAL.)
- [ ] With VSync on and a display rate within 1% of the core's fps, the game syncs to VSync and audio absorbs the difference.
- [x] With VSync off or a mismatched display, the loop is paced by audio and timer.

### E1.6 Battery saves (S)

**S1.6.1** As a player, I want in-game saves to persist so that I don't lose progress.
- [x] `RETRO_MEMORY_SAVE_RAM` is loaded from `<saves>/<rom-name>.srm` before the first `retro_run()` and written on unload.
- [x] It is also written every 30 seconds if changed, and on clean exit. A crash loses at most 30 seconds of saves.
- [x] Writes are atomic (write to a temp file, then rename).

### E1.7 Command line & ROM loading (S)

**S1.7.1** As a player, I want to launch a ROM from the command line or by double-clicking so that it boots immediately.
- [x] `retroz <path>` loads and runs the ROM with no GUI shown.
- [x] Paths with spaces and Unicode work on all three OSes.
- [x] `.zip` archives are opened, and the first file with a supported extension is loaded.
- [ ] Dropping a file onto the window loads it, replacing the current game after saving its SRAM.

**S1.7.2** As a developer, I want headless mode so that CI can run cores without a display.
- [x] `--headless --frames N` runs N frames without creating a window or audio device.
- [x] `--hash` prints a hash of the final framebuffer. It is stable across runs on the same core build.

---

## M2 — ZSNES GUI Engine

**Exit criteria:** The GUI renders at 256×224 with ZSNES's exact font, palette, window style and mouse cursor. Pressing Esc in-game pauses the game, shows the GUI over the frozen frame, and Esc again resumes. All widgets needed by M3 exist and have golden-image tests.

**Approach (decided during M2):** the GUI is a port of the ZSNES 1.51 GUI code rather than a redrawing. Data tables are extracted from the source, and each drawing routine is translated with ZSNES's own buffer layout, palette indices and arithmetic, so the output is pixel-identical by construction. Where this plan had guessed at ZSNES behaviour and the source said otherwise, the criteria below follow the source (noted inline). See `docs/zsnes-reference/gui.md`.

### E2.1 Reference capture (S)

**S2.1.1** As a developer, I want a library of reference screenshots from real ZSNES 1.51 so that fidelity can be measured objectively.
- [ ] Native-resolution screenshots of every menu, every dialog and the Esc overlay are captured from ZSNES 1.51 running natively or under DOSBox/Wine. They are stored in `docs/zsnes-reference/`.
- [ ] Each screenshot is listed in an index with the ZSNES version and capture method.
- [x] Palette RGB values and widget metrics (border widths, padding, title-bar height) are documented from the source (`docs/zsnes-reference/gui.md`). Screenshot confirmation is part of the two items above.

### E2.2 GUI framebuffer & palette (S)

**S2.2.1** As a developer, I want a 256×224 GUI framebuffer composited over the game so that the GUI matches ZSNES's resolution.
- [x] The GUI framebuffer is a CPU buffer (ZSNES's 288-wide indexed `vidbuffer`), converted and uploaded once per GUI frame.
- [x] ~~It composites over the game image with alpha.~~ The source shows ZSNES doesn't blend: it converts the frozen frame into its 31-step tinted backdrop ramp and draws the GUI over that. retroZ does the same (`gui/Background.cpp`).
- [x] It scales by the same integer factor and letterboxing as the game when the game is 256×224, and fits the window otherwise.

**S2.2.2** As a player, I want ZSNES's GUI colors, including customizable themes, so that it looks right and I can tweak it like in ZSNES.
- [ ] The default palette matches ZSNES 1.51 exactly. *Done from the source (`GUISetPal16`, including its overflow quirks, with unit tests); the per-pixel check against reference screenshots waits on E2.1.*
- [x] Window colors are derived from user-adjustable RGB values, as in ZSNES's GUI color options (`GuiColors`: background, title and window colors). The settings UI comes with M3's GUI OPTS window.

### E2.3 Font & text (S)

**S2.3.1** As a developer, I want the ZSNES GUI font as a bitmap asset so that text is pixel-identical.
- [x] `tools/extract-zsnes-assets.py` extracts the font (and the icons, pointer and snow tables) from the ZSNES 1.51 source into `assets/zsnes/ZsnesData.h`, with provenance (file, lines, license, source hashes) in `assets/zsnes/PROVENANCE.md`.
- [x] All glyphs ZSNES used are present, including its arrows, window-button symbols and halfwidth katakana.
- [x] Characters outside the set (e.g. Unicode filenames) are drawn as '?' and never crash; halfwidth katakana map to ZSNES's glyphs.

**S2.3.2** As a developer, I want text drawing with ZSNES's shadow and highlight styles so that labels look authentic.
- [x] Text styles ZSNES used: menu text with its diagonal gradient, shadowed window text, yellow headings, green values, greyed (disabled) items and the red underlined shortcut letter.
- [ ] Golden-image test: the menu bar ("GAME CONFIG CHEAT NETPLAY MISC") matches the reference pixel for pixel. *retroZ's render is pinned by `tests/golden/gui_*.png`; the comparison with a real ZSNES screenshot waits on E2.1.*

### E2.4 Widgets (L)

**S2.4.1** As a developer, I want a ZSNES window widget so that every dialog shares the same frame.
- [x] Draws the title bar, borders, body and drop shadow exactly as `GUIDrawWindowBox` does, with ZSNES's three depth shades.
- [x] Windows can be dragged by the title bar (not above the menu bar) and have a close button, as in ZSNES.
- [x] Multiple windows are z-ordered; clicking one brings it to the front, and the same click then acts on it.

**S2.4.2** As a developer, I want the standard controls so that all ZSNES screens can be built.
- [x] Button, checkbox, radio button, horizontal slider, text field (green text with blinking cursor), list box with scroll bar, key-binding field (bordered and plain), and tab strip (`gui/Window.h`).
- [x] ~~Each widget has normal, hover, pressed, focused and disabled visuals.~~ ZSNES has no hover or focus visuals. Widgets have the states ZSNES has: normal, pressed (buttons, scroll arrows), selected (checkbox, radio, tab) and the darker shades of windows that aren't in front. Keyboard focus is shown the ZSNES way (e.g. the reset dialog's red box).
- [x] Each widget has a golden-image test (`widgets_front`, `widgets_back`).

**S2.4.3** As a player, I want the menu bar and drop-down menus to work like ZSNES so that navigation is familiar.
- [x] The menu bar draws the top-level items. Clicking one opens its drop-down. ~~Hovering across items switches menus while one is open.~~ ZSNES switches menus on click only; hovering over a drop-down selects the row under the pointer.
- [x] Separators and disabled items render as in ZSNES; items that need a game are greyed out without one (`LoadDetermine`).
- [x] Menus can be operated entirely from the keyboard: arrows (skipping separators and wrapping like ZSNES's `MenuDat` tables), Enter, Esc, and ZSNES's letter hotkeys.

### E2.5 Mouse cursor & input routing (S)

**S2.5.1** As a player, I want the ZSNES mouse cursor in the GUI so that it feels authentic.
- [x] The OS cursor is hidden over the GUI, and the ZSNES pointer (with its depth-faking shadow) is drawn in GUI space.
- [x] Mouse coordinates are mapped correctly at every scale and letterbox configuration, including high-DPI (window points are converted to drawable pixels first). *Checked at 3× with letterboxing; not yet on a high-DPI display.*
- [x] Gamepad navigation of the GUI is supported with ZSNES's `JoyPad1Move` mapping: d-pad moves, A (east) selects, B (south) backs out, L/R page. ~~South selects, east backs out.~~

**S2.5.2** As a developer, I want input routed to the GUI or the game depending on state so that GUI keystrokes never reach the core.
- [x] While the GUI is open the core doesn't run, so it receives no input.
- [x] Closing the GUI releases all held keys: anything held at that moment is ignored by the game until it is released.

### E2.6 Esc overlay & background (M)

**S2.6.1** As a player, I want Esc to pause the game and show the GUI over it, like ZSNES.
- [x] Esc while running stops `retro_run()`, pauses audio (no buzzing loop), saves SRAM (as ZSNES did) and shows the GUI with the GAME menu open (`esctomenu`).
- [x] The frozen game frame is shown behind the GUI with ZSNES's treatment (the tinted greyscale backdrop). *From the source; screenshot comparison waits on E2.1.*
- [x] Esc again, or GAME → RUN, resumes. The game continues from exactly the paused frame. GAME → RESET asks for confirmation, then resets and resumes; GAME → QUIT quits.

**S2.6.2** As a player, I want the ZSNES snow effect so that the GUI feels alive.
- [x] Snowflake animation matches ZSNES's behavior: count, speed and drift, from its tables (first flake after 30 s, one more every ½ s, up to 200; state kept between visits; the 25 December sleigh).
- [ ] It can be toggled in GUI options, as in ZSNES. *`GuiOptions::snow` exists; the GUI OPTS window is M3.*

### E2.7 GUI state machine (S)

**S2.7.1** As a developer, I want a lifecycle state machine so that GUI and game states never conflict.
- [x] States: `NoGameGUI`, `Running`, `PausedGUI`, `Loading`, `Shutdown`. Transitions are explicit and logged (`app/Lifecycle.h`).
- [x] Unit tests cover every valid transition and reject invalid ones.

---

## M3 — ZSNES Menus & File Loader

**Exit criteria:** Every ZSNES 1.51 menu item exists. Each item is either fully functional, or present but disabled where the feature is out of scope (e.g. Netplay). Launching with no ROM opens the Load dialog. Settings persist across runs.

**Approach (as in M2):** each window is a port of its ZSNES routines (drawing, click handler, keys) in `src/gui/screens/`. Settings ZSNES had but retroZ can't honor are drawn greyed out rather than removed; every such decision is in `docs/zsnes-reference/divergences.md`. Items whose features belong to later milestones (savestates, cheats, hotkey actions, filters) say "isn't available yet" or keep their settings for that milestone.

### E3.1 Menu structure (S)

**S3.1.1** As a player, I want the same menus as ZSNES so that I can find everything where I expect it.
- [x] Top-level menus: **GAME**, **CONFIG**, **CHEAT**, **NETPLAY**, **MISC**, and the recent-games list (M2).
- [x] Items and order match ZSNES 1.51 (verified against `GUIGameMenuData` and friends in M2).
  - GAME: Load, Run, Reset, Save State, Open State, Pick State, Quit
  - CONFIG: Input, Devices, Chip Cfg, Options, Video, Sound, Paths, Saves, Speed
  - CHEAT: Add Code, Browse, Search
  - NETPLAY: Internet (greyed out, as in 1.51)
  - MISC: Misc Keys, GUI Opts, Movie Opt, Key Comb., Save Cfg, About
- [x] Items that need a game are greyed out without one, as in ZSNES (`LoadDetermine`); the layout never changes. CHIP CFG is greyed out for known non-SNES systems.
- [x] retroZ's **CORE OPTS** follows SPEED under CONFIG, after a separator. BIOS lives in CONFIG → PATHS rather than a menu item of its own.
- [x] Not yet implemented: DEVICES, CHIP CFG, MOVIE OPT and KEY COMB. say "isn't available yet"; the savestate and cheat items arrive in M5.

### E3.2 Load dialog (L)

**S3.2.1** As a player, I want ZSNES's Load dialog so that I can browse to and open any ROM.
- [x] Layout matches the ZSNES 1.51 Load window (`DisplayGUILoad`): file list, directory list, filename field, display-mode options and Load button. Golden image `window_load`.
- [x] It lists files with extensions for all supported systems, plus `.zip`. "Show all extensions" lists every file.
- [x] Directory navigation works, including `..`. Drives are listed on Windows and volumes on macOS (`/Volumes`), as `[name]` like ZSNES's drives.
- [x] Typing jumps to the first matching entry, as in ZSNES (`GUILoadKeysJumpTo`); a lone space picks one at random. Enter on typed text opens that folder or file.
- [x] Double-click, the LOAD button or Enter loads the ROM. The dialog remembers the last directory across runs (`[load] dir`).
- [x] Long filenames are cut to the list's width (23 characters for files, 11 for folders, 39 below the lists), as ZSNES did.
- [x] A directory with 10,000 entries opens in under 200 ms (27 ms for 10,000 files in the unit test; 43 ms for an 11,337-file folder in a debug build).
- [x] The recent-games list works: choosing a game loads it and moves it to the top; FREEZE DATA and CLEAR ALL DATA as in ZSNES. Games loaded from the command line or by drag and drop are added too.

**S3.2.2** As a player, I want retroZ to open the Load dialog when started without a ROM, like ZSNES.
- [x] `retroz` with no arguments opens the `NoGameGUI` state with the Load dialog open.
- [x] The background is the ZSNES GUI with no game frame behind it.

### E3.3 GAME menu actions (S)

**S3.3.1** As a player, I want Run, Reset and Quit to behave like ZSNES.
- [x] Run resumes, or is disabled when no game is loaded (M2).
- [x] Reset calls `retro_reset()` and resumes (M2).
- [x] Quit saves SRAM and config, then exits.

### E3.4 CONFIG screens (L)

**S3.4.1** As a player, I want the Input screen to rebind controls for each player so that I can use my preferred keys and pads.
- [x] The ZSNES Input window layout is reproduced, with the five player tabs and the device list. Golden image `window_input`.
- [x] Clicking a binding then pressing a key or gamepad button (or stick direction) assigns it; Esc clears it, as in ZSNES. SET KEYS asks for all twelve in turn.
- [ ] The button labels shown follow the loaded system, e.g. GBA shows L/R/A/B/Start/Select, N64 shows C-buttons and Z. *(The five 2D systems are covered. N64 controls come with M7.)*
- [x] Turbo buttons, diagonals, ALLOW U+D/L+R, TURBO AT 30HZ and USE PL3/4 AS PL1/2 work as in ZSNES's `ReadInputDevice`. Bindings are global, per system, or per game with GAME SPECIFIC.

**S3.4.2** As a player, I want the Video, Sound, Options, Paths, Saves and Speed screens so that I can configure retroZ the ZSNES way.
- [x] Each screen matches its ZSNES counterpart's layout (golden images `window_*`). Options with no meaning in retroZ are mapped to the nearest equivalent or shown greyed out; each decision is in `docs/zsnes-reference/divergences.md`.
- [x] Video: native 1×–6× window sizes, ratio-preserving and stretched fullscreen modes, aspect correction, VSync and the filters added in M6.
- [x] Sound: enable, stereo, reverse stereo, volume, and interpolation (as the SNES core's option). *(Latency stays at 64 ms in `retroz.cfg`; ZSNES had no latency control.)*
- [x] Paths: saves, screenshots, states, BIOS and an extra cores folder. The ROM folder is the Load window's.
- [x] Speed: fast-forward and slow-motion ratios, frame skip, emulation speed and their shortcut keys are stored and editable; they take effect with M5's speed control.
- [x] Every setting applies immediately, except PATHS and the Load window's FORCE switches, which apply from the next game loaded (as in ZSNES; noted in `divergences.md`, not in the window).

**S3.4.3** As a player, I want a Core Options screen in ZSNES style so that I can tweak core-specific settings.
- [x] Lists the current core's options from `SET_CORE_OPTIONS_V2` (or the older interfaces). *(Categories aren't shown separately yet.)*
- [x] Changing an option sets `GET_VARIABLE_UPDATE` to true on the next frame.
- [x] Values persist per core (`[core <name>]` sections in `retroz.cfg`).

### E3.5 MISC screens (M)

**S3.5.1** As a player, I want GUI Options so that I can toggle snow, adjust GUI colors and change GUI behavior like in ZSNES.
- [x] The GUI color RGB sliders update the palette live.
- [x] ZSNES 1.51's switches are reproduced where they apply, and all six background effects (none, snow, water A/B, burning, smoke) are ported from ZSNES's effect code.

**S3.5.2** As a player, I want Misc Keys and Key Comb. screens so that I can rebind hotkeys.
- [ ] Every hotkey from M5 can be rebound here, with conflict detection. *(MISC KEYS, SAVES and SPEED edit every ZSNES hotkey with ZSNES's defaults; the actions and conflict detection come with M5. KEY COMB. is not implemented yet.)*

**S3.5.3** As a player, I want an About screen in ZSNES style that credits ZSNES, libretro and the loaded core.
- [x] Shows the retroZ version, the loaded core's name, version and license, and credits for the ZSNES team and libretro.

### E3.6 Configuration persistence (S)

**S3.6.1** As a player, I want settings saved automatically so that they persist across runs.
- [x] `retroz.cfg` (INI) lives in the user data directory and is written on exit and on MISC → Save Cfg.
- [x] An unknown or corrupt config falls back to defaults for the bad keys only, and logs a warning.
- [x] Input settings use the global config, then the system profile in `systems/<system>.cfg`, then the per-game profile when GAME SPECIFIC is enabled.

---

## M4 — Multi-System (2D)

**Exit criteria:** With the appropriate libretro cores installed, NES, GB, GBC and GBA ROMs launch through the same `retroz <rom>` flow and the Load dialog with automatic core selection. Each system has correct aspect ratio, input labels and saves.

### E4.1 System registry & detection (M)

**S4.1.1** As a player, I want retroZ to know which system a ROM belongs to so that I never have to choose a core.
- [x] Extension map: `.nes/.fds/.unf/.unif` → NES; `.sfc/.smc/.fig/.swc/.bs/.st` → SNES; `.gb` → GB; `.gbc/.cgb` → GBC; `.gba` → GBA; `.cue/.chd/.pbp/.m3u/.iso` → PSX; `.z64/.n64/.v64` → N64.
- [x] Ambiguous extensions (`.bin`, `.zip` contents) are resolved by sniffing the header: NES cartridge/disk magic, GB/GBA logo regions, SNES LoROM/HiROM headers, N64 byte orders and PSX disc signatures. PSX and N64 playback are tracked in M7.
- [x] A ROM with an unknown extension and an unknown header gets the ZSNES-style message "Unsupported file", with no crash.
- [x] Unit tests cover detection against synthetic headers for every system.

**S4.1.2** As a player, I want retroZ to find the right core automatically so that games just run.
- [x] Each system has an ordered core preference list. The first available core in the first matching directory is used.
- [x] Core search order: user-configured path, user data `cores/`, bundled `cores/`, then system paths (`/usr/lib/libretro` on Linux).
- [x] If no core is found, the GUI says which core is needed and where to put it.
- [x] `--core <name|path>` overrides the choice for that run.

### E4.2 System integration (M)

**S4.2.1** As a player, I want NES games to work like SNES games do.
- [x] Mesen (or FCEUmm) loads `.nes` files. Video, audio, input and SRAM work. Aspect is configurable between pixel-perfect and 4:3.

**S4.2.2** As a player, I want GB and GBC games to work, with a sensible display.
- [x] Gambatte loads `.gb` and `.gbc`. The 160×144 image scales by integer factor and is centered.
- [x] GB colorization or palette choice is exposed through Core Options.

**S4.2.3** As a player, I want GBA games to work.
- [x] mGBA loads `.gba` with built-in BIOS emulation and can use `gba_bios.bin` from the configured BIOS directory.
- [x] 240×160 integer scaling. L/R are mapped by default.

**S4.2.4** As a player, I want the GUI to adapt to non-SNES resolutions so that it doesn't look broken.
- [x] The GUI stays 256×224 logically and scales to fit the window, independent of the game's resolution.
- [x] Golden tests cover the paused GUI over 160×144 GB and 240×160 GBA frames.

### E4.3 Per-system input profiles (S)

**S4.3.1** As a player, I want sensible default controls for every system.
- [x] Each system has default keyboard and gamepad mappings, documented in `docs/input.md`.
- [x] Input descriptors from `SET_INPUT_DESCRIPTORS` are used for button labels in the Input screen.

Linux verification used Mesen, FCEUmm, Gambatte and mGBA with synthetic test ROMs. The four M4 systems booted headless and through the Load dialog, with battery saves restored on reopen. Windows and macOS verification and a run with a real GBA BIOS are pending.

---

## M5 — Savestates, Hotkeys & Messages

**Exit criteria:** Savestate slots, hotkeys, on-screen messages, fast-forward and cheats behave like ZSNES on every 2D system.

### E5.1 Savestates (M)

**S5.1.1** As a player, I want ZSNES-style savestate slots so that I can save anywhere.
- [x] ZSNES 1.51's slots, named as ZSNES named them: `<game>.zst`, `.zs1`–`.zs9`, `.z10`–`.z99`, and `.zss` for the auto state. *(ZSNES 1.51 had 100 slots, ten on each of ten slot levels, not 10.)* Documented in `docs/zsnes-reference/divergences.md`.
- [x] Uses `retro_serialize_size` / `retro_serialize` / `retro_unserialize`. Cores that don't support it show "STATES NOT SUPPORTED BY CORE."
- [x] Each state file has a retroZ header with magic, version, core name and version, a timestamp and ZSNES's 64×56 picture. Loading a state from a different core version warns in the log but still tries.
- [x] Save and load take under 100 ms for 2D systems: an 815 KB Snes9x state (Yoshi's Island) saved in about 1 ms and loaded in under 1 ms in a debug build.

**S5.1.2** As a player, I want GAME → Save State / Open State / Pick State to work like ZSNES.
- [x] Pick State shows ZSNES's STATE SELECT window; the F3 shortcut shows ZSNES's in-game picker with the slot's picture. Golden images `window_state_select`, `osd_slot_picker`.
- [x] Save State and Open State ask in STATE CONFIRM, as ZSNES did, then act on the current slot. Golden image `window_state_confirm`.

### E5.2 Hotkeys (S)

**S5.2.1** As a player, I want ZSNES's default hotkeys so that muscle memory works.
- [x] Defaults match ZSNES 1.51's `cfg.psr`: F2/F3/F4 for save, pick and load state, ` for fast forward, P for pause, and so on. The full table is in `docs/zsnes-reference/hotkeys.md`.
- [x] Hotkeys work from keyboard and gamepad, with an optional hotkey-enable button for pads (`[hotkeys] enable_button`).
- [x] All hotkeys can be rebound (M3 S3.5.2).

### E5.3 On-screen messages (S)

**S5.3.1** As a player, I want ZSNES-style in-game messages so that I get feedback for actions.
- [x] Messages such as "STATE 0 SAVED." are drawn in ZSNES's 8×8 font at its position and colors (with SMALL and TRANSPARENT MESSAGES), for its 120 frames. Golden images `osd_*`.
- [x] Core messages from `SET_MESSAGE` and `SET_MESSAGE_EXT` are shown the same way.
- [x] The FPS counter and clock can be toggled, styled like ZSNES's; SHOW ROM INFO ON LOAD shows ZSNES's four lines.

### E5.4 Speed control (S)

**S5.4.1** As a player, I want fast-forward and slow motion so that I can skip slow parts.
- [x] Hold (or toggle) fast-forward to run at ZSNES's FASTFWD RATIO (default 10×). Sound is muted while fast, slow or paused.
- [x] Slow motion runs at SLOWDWN RATIO; EMU SPEED and its shortcuts, pause and frame advance work as in ZSNES.
- [x] `GET_FASTFORWARDING` reports the state to cores.

**S5.4.2** As a player, I want rewind so that I can undo mistakes, if ZSNES 1.51 had it.
- [x] ZSNES 1.51 had it (`zstate.c` BackupCVFrame / RestoreCVFrame). Ported: REWIND STATES deep, one state every REWIND INTERVAL fifths of a second, a second rewind within the interval going one further back, PAUSE AFTER REWIND.

### E5.5 Cheats (M)

**S5.5.1** As a player, I want to enter cheat codes the ZSNES way.
- [x] CHEAT → Add Code accepts Game Genie / Pro Action Replay codes (whatever the core accepts), passed to `retro_cheat_set`. Golden image `window_cheat`.
- [x] CHEAT → Browse lists codes with toggles and descriptions, like ZSNES.
- [x] Cheats persist per game in `<game>.cht` next to the battery save, in RetroArch's text format; ZSNES's binary `.cht` files load as PAR codes. AUTO-LOAD .CHT FILE AT GAME LOAD works.

**S5.5.2** As a player, I want ZSNES's cheat search so that I can find my own codes.
- [x] CHEAT → Search reproduces ZSNES's four-step search (exact or comparative, 1–4 bytes, decimal or hex) over `RETRO_MEMORY_SYSTEM_RAM`. Golden images `window_cheat_search*`.
- [x] Found addresses become RAM cheats, written before every frame as ZSNES did, with the PAR code equivalent shown for SNES.

### E5.6 Screenshots (S)

**S5.6.1** As a player, I want to take screenshots with a hotkey.
- [x] Saves a PNG (or BMP, per OPTIONS → SSHOTS) of the core's native-resolution frame to the screenshots path, named `<game>_00000.png` as ZSNES named them.
- [x] Shows "SNAPSHOT SAVED." (ZSNES saved silently).

Verified on Linux with Snes9x (Yoshi's Island, a Super FX game): F2/F4 save and load (including taps shorter than a frame), the F3 picker's slot choice, GAME → OPEN STATE, settings and SRAM saved on exit. M6 enabled the gamma shortcuts and corrected audio muting on the frame where the speed changes. Cheat scrollbar dragging, the F1 quick menu, core-specific BG and sound-channel shortcuts, and Windows and macOS verification remain open.

---

## M6 — Video Filters & Display

**Exit criteria:** The ZSNES filter set is available as shaders. Scaling, aspect and fullscreen modes match ZSNES's options where applicable, and frame pacing stays correct.

### E6.1 Shader pipeline (M)

**S6.1.1** As a developer, I want a multi-pass shader pipeline so that filters can be chained.
- [x] The core texture passes through optional shader FBOs before final scaling and OSD composition. FILTERED GUI applies the same effects to the pause menu when enabled.
- [x] Passes specify their output sizes and sample source texels directly. The final presenter supports nearest and bilinear sampling.
- [x] Shaders compile as GLSL 330 core (410 on macOS). A failed pass falls back to nearest-neighbor with an error message.

### E6.2 ZSNES filter set (M)

**S6.2.1** As a player, I want ZSNES's filters so that games look like they did in ZSNES.
- [x] The ZSNES 1.51 filter list is implemented: interpolation, 2xSaI, Super 2xSaI, Super Eagle, hq2x/hq3x/hq4x, scanlines (full, 50%, 25%) and NTSC composite.
- [ ] Visual comparison documented for the filters, with an original-executable interpolation capture still pending. [ZSNES 1.51 comparisons](docs/zsnes-reference/video-filters.md)
- [x] OpenGL tests cover handheld and console resolutions, including 512×448.

### E6.3 Display modes (S)

**S6.3.1** As a player, I want windowed and fullscreen modes so that I can play how I like.
- [x] Alt+Enter (Cmd+Ctrl+F on macOS) toggles borderless fullscreen.
- [x] Windowed scale presets of 1×–6× of native resolution.
- [x] Scaling modes include integer, aspect-correct and stretch. SNES and NES offer square pixels or 4:3.

**S6.3.2** As a player, I want smooth frame pacing in fullscreen.
- [ ] No more than 1 dropped or duplicated frame per minute on a physical 60 Hz display with VSync on. Debug timing is available. Linux timer pacing with Snes9x and HQ3x logged zero estimated misses and repeats in one minute.
- [ ] Verify VRR on a physical display. Borderless fullscreen requests SDL's adaptive swap interval when the driver exposes it and retains timer pacing on higher-refresh displays.

---

## M7 — Hardware-Rendered Systems (PSX & N64)

**Exit criteria:** PSX discs (`.cue/.bin`, `.chd`, `.pbp`, `.m3u`) and N64 ROMs boot via `retroz <file>` with GL hardware rendering. The ZSNES GUI overlay works on top of them. BIOS, analog input, rumble and disc swapping are supported.

### E7.1 Hardware render support (L)

**S7.1.1** As a developer, I want to support `SET_HW_RENDER` for OpenGL cores so that 3D systems can render.
- [x] Supports the `RETRO_HW_CONTEXT_OPENGL_CORE` and `RETRO_HW_CONTEXT_OPENGL` context types (the latter as a compatibility profile on Linux and Windows; macOS can't share one with its core profile).
- [x] Provides `get_current_framebuffer` (a frontend-owned FBO with depth/stencil as requested), `get_proc_address`, and `context_reset` / `context_destroy` callbacks.
- [x] Handles `bottom_left_origin` and `RETRO_HW_FRAME_BUFFER_VALID` frames correctly.
- [x] `GET_PREFERRED_HW_RENDER` returns OpenGL core.

**S7.1.2** As a developer, I want GL state isolation between the core and the frontend so that neither corrupts the other.
- [x] The core gets its own context, shared with retroZ's, from the start: cores such as GLideN64 cache GL state, so a reset can't be enough for all of them. The decision is documented in `docs/hw-render.md`.
- [x] The GUI overlay, filters and messages render on top of HW frames. Tested with the in-tree GL test core (`tests/hw_render_gl.cpp`); verification with both real cores is pending.
- [x] Toggling fullscreen or resizing keeps the core's context (it belongs to the window), so no context reset is needed and the game continues.

**S7.1.3** As a developer, I want macOS GL 4.1 core compatibility verified so that 3D cores work on Mac.
- [ ] Both cores render on Apple Silicon and Intel Macs under a 4.1 core context. *(Needs Macs and the cores.)*
- [x] Known limitations are documented: no compatibility-profile cores on macOS.

### E7.2 PlayStation (M)

**S7.2.1** As a player, I want PSX games to boot when I open a `.cue`, `.chd`, `.pbp` or `.m3u`.
- [x] SwanStation is the default; Beetle PSX HW is the alternate. *(The core preference list; booting a real game with each is pending.)*
- [ ] Software rendering works first. HW rendering with an internal resolution option is exposed through Core Options. *(Needs the cores; their own options appear in CORE OPTIONS.)*
- [x] Opening a `.bin` that has a matching `.cue` beside it uses the `.cue`. A lone `.bin` gets a generated cue sheet for cores that only take cue sheets, rather than a copy of the image.

**S7.2.2** As a player, I want clear BIOS handling so that I know what to do when a BIOS is missing.
- [x] A BIOS manifest lists the required filenames and known-good MD5s for each region (`src/systems/Bios.cpp`).
- [x] CONFIG → BIOS (a retroZ addition in ZSNES style) shows each BIOS file's status (found / missing / bad dump) and the BIOS directory. Golden images `window_bios_*`.
- [x] Opening a PSX game without a BIOS opens that window with "PSX BIOS NOT FOUND.", logs the files and folder, and does not crash.

**S7.2.3** As a player, I want to swap discs in multi-disc games.
- [x] Supports `SET_DISK_CONTROL_INTERFACE` and the `_EXT` version.
- [x] GAME → DISC (a retroZ window, golden image `window_disc`) and shortcuts open and close the tray and change discs.
- [ ] `.m3u` playlists load every disc. *(The core reads them; verification with a real core is pending.)*

**S7.2.4** As a player, I want memory cards saved automatically.
- [ ] Memory card SRAM persists per game, same as other systems' saves. *(The battery-save path handles it; verification with a real core is pending.)*

### E7.3 Nintendo 64 (L)

**S7.3.1** As a player, I want N64 games to boot when I open a `.z64`, `.n64` or `.v64`.
- [ ] Mupen64Plus-Next with GLideN64 is the default, and its dynarec is enabled on x86_64 and arm64. *(Preference list in place; needs the core.)*
- [ ] Byte-swapped formats (`.v64`, `.n64`) load correctly (handled by the core; verified).
- [ ] A test set of 10 well-known homebrew and test ROMs boots and renders correctly on all three OSes.

**S7.3.2** As a player, I want N64 analog sticks and C-buttons on my gamepad.
- [x] Analog sticks go to `RETRO_DEVICE_ANALOG` with a configurable radial deadzone and sensitivity (`[input] analog_deadzone`, `analog_sensitivity`).
- [x] C-buttons are on the right stick (Mupen64Plus-Next's default mapping), and the core's options can move them to face buttons.
- [x] Keyboard fallback gives the left stick 8 directions from the D-pad keys, with a walk key (left Shift) for half tilt.

**S7.3.3** As a player, I want rumble on supported gamepads.
- [x] Supports `GET_RUMBLE_INTERFACE`, mapped to SDL3 gamepad rumble. It can be turned off with `[input] rumble`.

**S7.3.4** As a player, I want the ZSNES GUI to look right over high-resolution 3D output.
- [x] The GUI stays 256×224 and scales nearest-neighbor over a 640×480 or upscaled frame, taking the same 4:3 area of the window as on SNES.
- [x] Golden test: GUI composite over a fixed 640×480 frame (`gui_paused_n64`).

### E7.4 Performance (S)

**S7.4.1** As a player, I want PSX and N64 at full speed on modest hardware.
- [ ] On a reference mid-range machine (documented in `docs/perf.md`), both systems hold full speed at 1× internal resolution on all three OSes.
- [ ] The frontend adds no more than 1 ms per frame (profiled).

Linux verification so far used the in-tree GL test core: it renders at full speed (59.98 of 60 fps) in the windowed app, the right way up, with filters, GUI and messages over it. The open items need Beetle PSX HW or SwanStation, Mupen64Plus-Next, a PSX BIOS, test content and Macs.

---

## M8 — Packaging & Release

**Exit criteria:** Tagging a release produces downloadable, installable builds for all three OSes with cores bundled. On macOS the app is signed and notarized and opens without Gatekeeper warnings.

### E8.1 Core acquisition (M)

**S8.1.1** As a developer, I want a script that fetches pinned core builds so that releases are reproducible.
- [x] `tools/fetch-cores.py` downloads the listed cores for a given OS and architecture from the libretro buildbot and verifies them by SHA-256. Linux x86_64 is pinned; for Apple Silicon Macs there are only nightly builds, so it takes the latest and records which. Windows needs an entry in the lock file.
- [x] Versions and hashes are pinned in `cores.lock.json`: one buildbot stable archive (1.22.2), so the pin never moves.

**S8.1.2** As a packager, I want cores built from source in CI eventually so that releases don't depend on nightlies.
- [ ] A CI workflow builds each default core from a pinned commit for each target. Output is cached and attached to releases.
- [ ] Each core's license is recorded and shipped in `licenses/`. Done for the Linux AppImage (`usr/share/licenses/retroz/cores/`, from pinned license files).

### E8.2 Windows (S)

**S8.2.1** As a player on Windows, I want a portable download that just works.
- [x] Windows builds stage the portable ZIP, with statically linked SDL3, licenses, and cores
      in the development package. Tags use the core-free distribution policy in §8.
- [x] `portable.txt` beside the executable selects the `retroz-data` folder for settings and saves.
- [x] The NSIS installer registers game formats under **Open with** and includes an uninstaller.
- [ ] Runs on a clean Windows 10 and 11 VM.

### E8.3 macOS (M)

**S8.3.1** As a player on macOS, I want a proper `.app` that opens without warnings.
- [ ] Universal (arm64 + x86_64) `retroZ.app` with cores in `Contents/PlugIns/cores/`.
- [ ] Signed with hardened runtime and entitlements: `com.apple.security.cs.allow-jit` (for dynarecs), plus `disable-library-validation` only if user-supplied cores are supported.
- [ ] Notarized and stapled. A clean macOS VM opens it with no Gatekeeper prompt beyond the standard first-launch one.
- [ ] `Info.plist` declares document types for ROM extensions, so double-click and "Open With" work.
- [ ] Shipped as a `.dmg`.

### E8.4 Linux (S)

**S8.4.1** As a player on Linux, I want a single-file download.
- [x] An AppImage with bundled cores that runs on Ubuntu 22.04+, Fedora and Arch/CachyOS. Built in an Ubuntu 22.04 container with static SDL3 and libstdc++; CI smoke-tests it on Ubuntu 22.04 and 24.04, Debian 12, Fedora and Arch (`docs/packaging.md`).
- [x] A `.desktop` file with MIME associations for ROM types (`packaging/linux/retroz.desktop`).
- [ ] Optional: a Flatpak manifest (stretch goal).

### E8.5 Release automation (S)

**S8.5.1** As a packager, I want tagging `vX.Y.Z` to produce a GitHub release with all artifacts.
- [ ] One workflow builds, signs, notarizes, packages and uploads every artifact, along with checksums and changelog notes. `package.yml` does this for Linux: a `vX.Y.Z` tag creates the release with the AppImage, its `.sha256` and generated notes, and each push to `main` refreshes the `continuous` prerelease.

---

## M9 — Robustness & Documentation (v1.0)

**Exit criteria:** There are no known crashers, the docs are complete, and the Classic-menu golden-image tests pass.

### E9.1 Classic-menu fidelity audit (M, after v1.0)

**S9.1.1** As a player, I want retroZ to be indistinguishable from ZSNES at a glance.
- [ ] Every reference screenshot has a matching retroZ golden image. Pixel diff is 0, or the differences are listed in `divergences.md` with a reason.
- [ ] Behavior checklist verified side by side with ZSNES: menu open/close timing, keyboard navigation, cursor behavior, message timing, Esc semantics.

### E9.2 Robustness (S)

**S9.2.1** As a player, I want retroZ never to lose my saves or crash on bad input.
- [ ] Fuzzing on the archive loader and header sniffing (libFuzzer, 1 hour, no crashes). *The archive loader is fuzzed since SX2.2, for minutes so far and 60 s in each CI run.*
- [ ] Corrupt savestates and SRAM files are rejected gracefully.
- [ ] A crash in a core is caught where possible, and SRAM is flushed regularly (S1.6.1) to limit loss.

### E9.3 Documentation (S)

**S9.3.1** As a player, I want a short README so that I can get started.
- [ ] Covers installation per OS, where to put BIOS files, the default controls and hotkeys, and supported formats.

**S9.3.2** As a developer, I want architecture and contribution docs.
- [ ] `docs/architecture.md`, `docs/config.md` and `docs/zsnes-reference/` are complete. A CONTRIBUTING guide covers the golden-image workflow.

---

## M10 — Nintendo DS

**Exit criteria:** A DS game boots from the LOAD GAME window with the bundled core and no BIOS files, plays with keyboard or gamepad, and takes touches from the mouse; cheats, savestates and the GUI work as on the other handhelds.

### E10.1 System and core (S)

**S10.1.1** As a player, I want DS games recognized and started like any other.
- [x] `SystemId::NDS`: `.nds`, `.dsi`, `.ids`; detected by header too (the Nintendo logo at 0xC0 and its CRC, 0xCF56, at 0x15C). Square pixels and integer scaling, as a handheld.
- [x] melonDS DS (GPL-3.0) is the default core, DeSmuME the alternate. melonDS DS 1.2.0 from the pinned buildbot 1.22.2 archive is bundled in the AppImage, with its license, pinned in `cores.lock.json`.
- [x] Games boot without BIOS files (melonDS DS's built-in firmware and FreeBIOS). CONFIG → BIOS lists the optional `bios7.bin` and `bios9.bin` (MD5-checked) and `firmware.bin` (any dump).
- [x] The window fits the desktop: a mode's scale is lowered when the 256×384 picture wouldn't fit, and the window is kept on screen. This applies to every system.
- [x] Verified on Linux with *1001 Touch Games* and *GoldenEye 007*: both run at full speed (60.4 fps measured) through menus and briefings.

### E10.2 Touchscreen (M)

**S10.2.1** As a player, I want to touch the bottom screen with the mouse.
- [x] In game, the mouse over the picture is libretro's `RETRO_DEVICE_POINTER` (−0x7fff…0x7fff across the picture, clamped and flagged offscreen outside it; pressed with the primary button). melonDS DS maps it to the touchscreen for its current layout.
- [x] Verified by tapping through *1001 Touch Games*' profile screens and GoldenEye's setup screens.
- [x] Gamepads: the right stick moves melonDS DS's cursor and R2 touches; L2, L3 (microphone) and R3 (next layout) reach the core.
- [ ] Keyboard bindings for L2, R2, L3 and R3 (the INPUT window has ZSNES's twelve buttons).
- [x] The libretro microphone interface (melonDS DS substitutes silence without it): SX1.4 in [expansion-backlog.md](expansion-backlog.md).

### E10.3 Cheats and messages (S)

**S10.3.1** As a player, I want cheats and core messages to work on the DS like elsewhere.
- [x] Action Replay DS codes (lines of two 8-digit words) are checked and passed to melonDS DS. CHEAT SEARCH covers the 4 MB of main RAM at `02000000`; the code equivalent is an Action Replay type-2 write.
- [x] `test_core_cheats.cpp` runs melonDS DS on a DS ROM it writes (ARM9 copying bytes, ARM7 taking VBlank interrupts, which is when melonDS runs Action Replay codes) and checks codes, joined codes, RAM cheats, reset and savestates.
- [x] Core status lines (`SET_MESSAGE_EXT` type STATUS, melonDS DS's every-frame "Layout 1/2") stay off ZSNES's message line and are logged only when they change.

---

## 6. Post-1.0 Backlog (unscheduled)

Quality-of-life features (cheats on every system, soft-patching, save safety, per-game
settings and more) have their own backlog with stories in [docs/backlog.md](docs/backlog.md).
GUI themes beyond ZSNES's (Blackbird and Win32 Classic) are planned in
[docs/themes-plan.md](docs/themes-plan.md) as M11. GameCube and Wii through Dolphin, built
from a submodule that can be moved to any Dolphin release tag, are planned in
[docs/dolphin-plan.md](docs/dolphin-plan.md) as M12. More systems, more platforms and the
frontend features they need (including most of the items listed below) have epics and stories
in [expansion-backlog.md](expansion-backlog.md). What stands between today's builds and a release
anyone can download is ordered in [backlog.md](backlog.md).

- Vulkan HW render path (MoltenVK on macOS) for ParaLLEl-RDP/RSP N64 and Vulkan PSX renderers.
- Rewind, if it isn't in v1.0.
- Movie recording and playback (ZSNES had `.zmv` movies).
- Netplay through libretro netplay protocols, with the ZSNES NETPLAY menu enabled.
- ~~7z archive support.~~ Done: SX2.2 in [expansion-backlog.md](expansion-backlog.md).
- Additional systems (Genesis, Master System, PC Engine) in the same UI.
- Core updater in a ZSNES-style window.
- Steam Deck / handheld controller-only mode.

---

## 7. Testing Strategy

| Layer | What | How |
|---|---|---|
| Unit | Config parsing, system detection, path handling, pixel conversion, state headers, state machine | doctest, run on every CI target |
| GUI golden images | Every widget and screen | Render the 256×224 GUI framebuffer headless, compare to `tests/golden/*.png`. Any pixel difference fails. `--update-golden` regenerates. |
| Core integration | Boot, run N frames, hash framebuffer and audio, save/load a state and confirm determinism | Headless mode with freely licensed homebrew and test ROMs only; no commercial ROMs in the repo. Linux CI uses Mesa llvmpipe for GL. |
| Timing | Frame rate accuracy, A/V drift | Instrumented runs that emit metrics. Thresholds as in the acceptance criteria. |
| Manual | Feel, audio quality, controller behavior, per-OS quirks | Release checklist in `docs/release-checklist.md`. |

---

## 8. Licensing

- **retroZ code:** GPLv2-or-later. This keeps it compatible with ZSNES-derived assets (GPLv2) and most cores.
- **ZSNES-derived code** (`src/gui/`, ported from the ZSNES 1.51 GUI) and data (`assets/zsnes/`) are GPL-2.0-only, as ZSNES is. A build of retroZ is therefore distributed under GPL version 2.
- **ZSNES-derived assets** (font glyphs, palette values, cursor, layout metrics) come from the GPLv2 ZSNES source. Provenance is recorded in `assets/*/PROVENANCE.md`.
- **Bundled fonts and libraries:** IBM Plex Sans (SIL OFL 1.1, `assets/fonts/plex-sans/`) is built into the binary for the GUI themes, and stb_truetype (MIT or public domain) draws it. Both licenses ship in the AppImage.
- **Cores** keep their own licenses and are loaded dynamically: Snes9x (non-commercial), mGBA (MPL-2.0), Gambatte (GPLv2), SameBoy (MIT), Mesen (GPLv3), SwanStation (GPLv3), Mupen64Plus-Next (GPLv2). License texts ship in `licenses/`.
- **Distribution channels:** the tagged Flathub, AUR, Homebrew and winget packages
  contain retroZ without libretro core binaries. The tagged release uses the same
  policy. Use this policy for Mesen, SwanStation and melonDS DS, as well as the
  non-commercial Snes9x, Genesis Plus GX and PicoDrive. The buildbot supplies independent
  downloads, which players may install under each core's terms. A distribution that combines
  GPL-2.0-only and GPL-3.0-only code needs a compatibility review before release. The
  release owner still needs to review any development download that bundles those cores.
  [Distribution channels](docs/packaging.md#distribution-channels) · [GPLv3 rationale, §13](https://www.gnu.org/licences/gpl3-final-rationale.pdf#page=18)
- **Never shipped:** BIOS files and ROMs.

---

## 9. Risks & Mitigations

| Risk | Impact | Likelihood | Mitigation |
|---|---|---|---|
| macOS drops OpenGL entirely | PSX/N64 HW rendering breaks on Mac | Low (short term) | Keep HW render behind an interface. Vulkan/MoltenVK path in the post-1.0 backlog. |
| GL state conflicts with HW cores | Corrupted GUI or game output | Medium | S7.1.2 state reset, with a shared-context fallback. Test both default cores early (spike in M1/M2). |
| Exact ZSNES visuals are hard to reproduce from source alone | Fidelity falls short of the goal | Medium | Reference screenshot capture (E2.1) and pixel-diff golden tests from the start. |
| Core API quirks per core | Per-core bugs, inconsistent behavior | High | Integration tests per default core. Pin core versions. Use the reference RetroArch behavior when unsure. |
| A/V sync on varied displays and audio devices | Crackle or stutter | Medium | Dynamic rate control, configurable latency, timing metrics in CI. |
| macOS signing and JIT entitlements | Dynarec cores crash or are blocked | Medium | Do E8.3 early in a CI spike (after M1) rather than at the end. |
| Licensing incompatibility | Release blocked | Low–Medium | Licensing review (§8) before M8. |
| Scope creep (RetroArch parity) | v1.0 never ships | High | Non-goals (§1.2). Anything not in ZSNES 1.51 or required by a core goes to the backlog. |

---

## 10. Early Spikes (do before committing to M2+)

1. **HW render spike (2–3 days, after M1):** Boot Mupen64Plus-Next in a bare GL context on Linux and macOS, and draw one GUI quad on top. This validates E7.1 risks early.
2. **macOS signing spike (1 day, after M1):** Sign and notarize the M1 build with JIT entitlements in CI.
3. **ZSNES asset extraction spike (1–2 days, start of M2):** Extract the font and palette from the 1.51 source and render "GAME CONFIG CHEAT NETPLAY MISC" side by side with a real screenshot.

---

## 11. Open Questions

1. **Exact ZSNES version:** 1.51 (proposed) or 1.42 (the classic DOS era, which looks slightly different)?
2. **Behind the GUI on 3D systems:** keep the frozen frame dimmed like SNES, or use a different treatment for high-resolution output?
3. **User-supplied cores on macOS:** supported. The app is signed with the hardened runtime
   and `disable-library-validation` so it can load cores signed by other developers or
   supplied by the player. CONFIG → CORES verifies downloads against the signed release
   list before installing them.
4. **Default NES core:** Mesen (GPLv3, most accurate) or FCEUmm (GPLv2, simpler licensing)?
5. **GB vs GBC:** should one core (Gambatte) handle both, or should GB games optionally run in GBC mode for colorization?
