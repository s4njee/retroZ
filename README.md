<div align="center">

<img src="packaging/linux/retroz.png" width="96" alt="retroZ icon">

# retroZ

**A cross-platform game library and libretro frontend with Classic menus based on ZSNES 1.51.**

[![CI](https://github.com/s4njee/retroZ/actions/workflows/ci.yml/badge.svg)](https://github.com/s4njee/retroZ/actions/workflows/ci.yml)
[![Package](https://github.com/s4njee/retroZ/actions/workflows/package.yml/badge.svg)](https://github.com/s4njee/retroZ/actions/workflows/package.yml)
[![Download](https://img.shields.io/badge/download-Linux%20and%20macOS-2c3c8c)](https://github.com/s4njee/retroZ/releases/tag/continuous)
[![License: GPL-2.0](https://img.shields.io/badge/license-GPL--2.0-blue)](LICENSE)

<img src="docs/screenshots/gui-game-menu.png" width="768" alt="The ZSNES GAME menu over Chrono Trigger, paused">

</div>

The Classic menus draw ZSNES's windows, bitmap font, mouse pointer and effects on a 256×224 canvas. CI checks the menus against golden images. [libretro](https://www.libretro.com/) cores provide emulation.

retroZ opens to the library. Browse games by console, add favourites, and show pictures and videos found by [Skyscraper](https://github.com/Gemba/skyscraper). Opening a game file directly skips the library scan. Choose **Classic menus** in the library or pause menu, or set `[gui] frontend=zsnes` in `retroz.cfg` to start with them.

> **Status** — NES, SNES, Game Boy, Game Boy Color, Game Boy Advance and Nintendo DS support savestates, rewind, cheats, fast-forward and video filters. The DS touchscreen works with the mouse. Sega 8- and 16-bit systems, PC Engine and SuperGrafx, Neo Geo Pocket, WonderSwan, Virtual Boy and the Atari systems also support savestates and rewind. PlayStation and Nintendo 64 have been tested with OpenGL in their bundled cores. Saturn supports disc playlists and per-game backup memory, and Dreamcast uses Flycast with per-game VMUs. FinalBurn Neo supports arcade ZIPs and vertical video. See the [roadmap](#roadmap).

## Contents

- [Screenshots](#screenshots)
- [Features](#features)
- [Systems and cores](#systems-and-cores)
- [Installation](#installation)
- [Getting started](#getting-started)
- [Keyboard and gamepad](#keyboard-and-gamepad)
- [Video filters and display](#video-filters-and-display)
- [Patches (translations and hacks)](#patches-translations-and-hacks)
- [Savestates, rewind and cheats](#savestates-rewind-and-cheats)
- [Files and folders](#files-and-folders)
- [Tech stack](#tech-stack)
- [Architecture](#architecture)
- [Building from source](#building-from-source)
- [Testing and development](#testing-and-development)
- [Roadmap](#roadmap)
- [Documentation](#documentation)
- [Credits and license](#credits-and-license)

## Screenshots

These were captured from the running app: the Linux AppImage with its bundled Snes9x core playing Chrono Trigger, and melonDS DS playing GoldenEye 007.

| | |
|---|---|
| <img src="docs/screenshots/load-game.png" width="400" alt="LOAD GAME window"><br>**LOAD GAME.** In Classic menus, type a filename to jump to the first match. | <img src="docs/screenshots/title.png" width="400" alt="Chrono Trigger title screen"><br>**In game.** The game fills a 4:3 viewport. Esc opens the pause menu. |
| <img src="docs/screenshots/gui-config-menu.png" width="400" alt="CONFIG menu"><br>**CONFIG menu.** Every ZSNES menu, plus retroZ's CORE OPTS and BIOS. Mouse, keyboard letters and the gamepad all work. | <img src="docs/screenshots/video-modes.png" width="400" alt="VIDEO CONFIG modes tab"><br>**VIDEO → MODES.** Native 1×–6× windows and two fullscreen modes, with ZSNES's legend. |
| <img src="docs/screenshots/video-filters.png" width="400" alt="VIDEO CONFIG filters tab"><br>**VIDEO → FILTERS.** 2xSaI, Super Eagle, Super 2xSaI, HQ2x–4x, NTSC, scanlines, grayscale, bilinear. | <img src="docs/screenshots/ntsc.png" width="400" alt="NTSC filter in game"><br>**NTSC filter.** Shay Green's snes_ntsc, as in ZSNES, running as a GLSL shader. |
| <img src="docs/screenshots/input.png" width="400" alt="INPUT DEVICE window"><br>**INPUT.** Five players, keyboard or gamepad, turbo and diagonal keys, per-game bindings. | <img src="docs/screenshots/core-options.png" width="400" alt="CORE OPTIONS window"><br>**CORE OPTIONS.** The core's own settings, with descriptions, in ZSNES style. |
| <img src="docs/screenshots/cheat-search.png" width="400" alt="CHEAT SEARCH window"><br>**CHEAT SEARCH.** ZSNES's exact and comparative RAM search; results become cheats. | <img src="docs/screenshots/slot-picker.png" width="400" alt="Savestate slot picker"><br>**F3 slot picker.** 100 savestate slots with thumbnails, drawn in ZSNES's 8×8 game font. |
| <img src="docs/screenshots/reset-confirm.png" width="400" alt="RESET GAME confirmation"><br>**Dialogs.** RESET, state confirmation and the rest behave like ZSNES, keyboard shortcuts included. | <img src="docs/screenshots/about.png" width="400" alt="ABOUT window"><br>**ABOUT.** Shows the version, the running core and its license. |
| <img src="docs/screenshots/ds-game.png" width="267" alt="GoldenEye 007 on the Nintendo DS, both screens"><br>**Nintendo DS.** Both screens, stacked; click the bottom one with the mouse to touch it. | <img src="docs/screenshots/ds-gui.png" width="400" alt="The GAME menu over a paused DS game"><br>**The GUI over a DS game.** The same menus, over both screens. |

<p align="center"><img src="docs/screenshots/state-saved.png" width="384" alt="STATE 0 SAVED message"><br><em>On-screen messages use ZSNES's font, position and timing: F2 shows "STATE 0 SAVED."</em></p>

## Features

**The ZSNES GUI, rebuilt**
- All five menus (GAME, CONFIG, CHEAT, NETPLAY, MISC), the recent-games list and every window, drawn into a 256×224 indexed canvas with ZSNES's palette, font, icons, shadows and window chrome.
- ZSNES's backgrounds and effects: the snow, water, smoke and burn effects, custom GUI colors, and the transparent overlay over the paused game.
- Mouse, keyboard (arrows, Enter, Esc and the underlined letters) and gamepad navigation, as in ZSNES.
- 54 golden images (menus, windows, widgets, effects, fonts) are compared pixel for pixel in CI, so the GUI can't drift.

**Playing**
- Automatic system detection by extension and by ROM header (iNES, N64 byte orders, GBA, DS and GB logos, SNES headers, PlayStation ISO volumes), including inside `.zip` and `.7z` files.
- Accurate pacing to the core's frame rate, dynamic audio rate control, vsync and adaptive sync.
- Battery saves per system, per-game input bindings, a 10-game recent list, drag and drop.
- IPS, UPS and BPS patches (translations, hacks) applied automatically when a game loads, without changing the file.
- Five players with keyboard or gamepad; hot-plugged controllers; turbo and diagonal keys.

**ZSNES conveniences**
- 100 savestate slots (`.zst`, `.zs1`–`.z99`) with thumbnails and the F3 picker; auto-save state.
- Rewind, fast-forward, slow motion, frame advance and ZSNES's emulation-speed steps.
- On-screen messages, FPS counter and clock, in ZSNES's fonts and positions.
- Cheats on every system: Game Genie, Pro Action Replay, GameShark, Action Replay and CodeBreaker codes, checked before they reach the core; ZSNES's RAM cheat search over each system's RAM; RetroArch `.cht` files and ZSNES binary cheat files ([guide](docs/cheats.md)).
- Snapshots to PNG or BMP.
- Input movies with chapters, and lossless AVI dumps from a movie or live play.

**Video**
- ZSNES's filter set as GLSL shaders: 2xSaI, Super Eagle, Super 2xSaI, HQ2x/3x/4x, NTSC, scanlines (25%, 50%, full), grayscale, gamma, bilinear.
- Native 1×–6× window sizes, ratio-preserving or stretched fullscreen, 4:3 aspect correction and integer scaling.

**Nintendo DS**
- Both screens in one window, sized to fit the desktop; melonDS DS's other layouts (side by side, one screen, hybrid) are in CONFIG → CORE OPTS.
- The mouse is the stylus: the left button touches the bottom screen. A gamepad's right stick works too.
- No BIOS needed: melonDS DS has free replacements built in, and uses real dumps if you add them.

**Hardware-rendered systems**
- PlayStation and Nintendo 64 cores render through their own shared OpenGL context and framebuffer.
- BIOS manifest with MD5 checks, multi-disc games with tray control, generated cue sheets for bare `.bin` images.
- Analog sticks with deadzone and sensitivity, a keyboard stick with a walk key, and rumble.

## Systems and cores

retroZ picks the first available core in preference order. Development packages can include cores. The tagged packages described in the [packaging guide](docs/packaging.md#core-distribution-decision) require separately installed cores.

| Tier | Meaning |
|---|---|
| Supported | A core ships on every release OS, passes CI and meets the real-game checks in [R9](backlog.md#r9--checked-on-real-machines-with-real-games). |
| Preview | A core is integrated. Distribution or real-game verification is pending. |
| Add-on | Install a separate core or emulator using the links below. |

The proposed Supported systems for 1.0 are NES, SNES, Game Boy and Color, Game Boy Advance, Nintendo DS, Genesis, Master System, Game Gear, Sega CD and 32X. They are labelled Preview while distribution and game checks are pending. PlayStation and Nintendo 64 have their own verification milestone.

Use **Classic menus → CONFIG → CORES** for cores offered by the package's catalog. GameCube, Wii, PSP and Wii U use the source-checkout installers listed below. Switch, PlayStation 2 and Nintendo 3DS can use a separately installed emulator.

| System | Tier | File types | Default core | Alternate | BIOS |
|---|---|---|---|---|---|
| Super Nintendo | Preview | `.sfc` `.smc` `.swc` `.fig` `.bs` `.st` | **snes9x** (Snes9x 1.63) | `bsnes` | none |
| NES / Famicom | Preview | `.nes` `.fds` `.unf` `.unif` | **mesen** (Mesen 0.9.9) | `fceumm` | `disksys.rom` for FDS |
| Game Boy | Preview | `.gb` | **gambatte** | `sameboy` | none |
| Game Boy Color | Preview | `.gbc` `.cgb` | **gambatte** | `sameboy` | none |
| Game Boy Advance | Preview | `.gba` | **mgba** (mGBA 0.11) |  | optional `gba_bios.bin` |
| PlayStation | Preview | `.cue` `.chd` `.pbp` `.m3u` `.iso` (and `.bin`) | **swanstation** | `mednafen_psx_hw` (Beetle PSX HW) | required: `scph5500/5501/5502.bin`, `scph1001.bin`, `scph7001.bin` or `scph101.bin` |
| Nintendo 64 | Preview | `.z64` `.n64` `.v64` | **mupen64plus_next** | `parallel_n64` | none |
| Nintendo DS | Preview | `.nds` `.dsi` `.ids` | **melondsds** (melonDS DS 1.2.0) | `desmume` | optional `bios7.bin`, `bios9.bin`, `firmware.bin` (built-in replacements) |
| GameCube, Wii | Add-on | `.iso` `.gcm` `.rvz` `.gcz` `.wia` `.ciso` `.wbfs` `.wad` `.tgc` `.dol` `.elf` `.m3u` | **dolphin** (installed from a checkout with `tools/install-dolphin.py`; not bundled yet) | — | optional GameCube IPL in `dolphin-emu/Sys/GC/<region>/IPL.bin` |
| Wii U | Add-on | `.wua` `.wux` `.wud` `.rpx` `.tmd` | **cemu** (install separately with `tools/install-cemu.py`) | — | a disc key for `.wux` and `.wud` only |
| PlayStation Portable | Add-on | `.cso` `.prx` `.elf` PSP `.iso`, `.chd` and `.pbp` | **ppsspp** (install separately with `tools/install-ppsspp.py`) | — | none |
| Genesis / Mega Drive | Preview | `.md` `.gen` `.smd` `.bin` | **genesis_plus_gx** | — | optional `bios_MD.bin` |
| Master System | Preview | `.sms` (and headered `.bin`) | **genesis_plus_gx** | — | optional `bios_U.sms`, `bios_E.sms` or `bios_J.sms` |
| Game Gear | Preview | `.gg` (and headered `.bin`) | **genesis_plus_gx** | — | optional `bios.gg` |
| Sega CD / Mega-CD | Preview | `.cue` `.chd` `.iso` `.bin` `.m3u` | **genesis_plus_gx** | — | required for the disc's region — `bios_CD_U.bin`, `bios_CD_E.bin` or `bios_CD_J.bin` |
| Sega 32X | Preview | `.32x` (and headered `.bin`) | **picodrive** | — | none |
| Saturn | Preview | `.cue` `.chd` `.iso` `.bin` `.m3u` | **mednafen_saturn** (Beetle Saturn) | `kronos` on Linux and Windows | `sega_101.bin` or `mpr-17933.bin` |
| Dreamcast | Preview | `.gdi` `.cdi` `.chd` | **flycast** | — | built-in replacement, optional `dc/dc_boot.bin` and `dc/dc_flash.bin` |
| PlayStation 2 | Add-on | `.iso` `.chd` `.bin` `.zso` `.m3u` | optional LRPS2 (x86-64) or ARMSX2 (ARM64) | installed PCSX2 app | PS2 BIOS |
| Nintendo 3DS | Add-on | `.3ds` `.cci` `.cxi` `.3dsx` | optional Azahar libretro core | installed Azahar app | game-specific system files |
| PC Engine / TurboGrafx-16, SuperGrafx | Preview | `.pce` `.sgx` | **mednafen_pce** (Beetle PCE) | — | none |
| PC Engine CD / TurboGrafx-CD | Preview | `.cue` `.chd` `.iso` | **mednafen_pce** (Beetle PCE) | — | required `syscard3.pce` |
| Neo Geo Pocket / Color | Preview | `.ngp` `.ngc` | **mednafen_ngp** (Beetle NeoPop) | — | none |
| WonderSwan / Color | Preview | `.ws` `.wsc` | **mednafen_wswan** (Beetle Cygne) | — | none |
| Virtual Boy | Preview | `.vb` `.vboy` | **mednafen_vb** (Beetle VB) | — | none |
| Atari 2600 | Preview | `.a26` | **stella** | — | none |
| Atari 7800 | Preview | `.a78` and headered `.bin` | **prosystem** | — | optional `7800 BIOS (U).rom` or `7800 BIOS (E).rom` |
| Atari Lynx | Preview | `.lnx` `.lyx` | **handy** | — | optional `lynxboot.img` |
| Arcade | Preview | named `.zip` sets | **fbneo** (FinalBurn Neo) | — | board-specific BIOS archives such as `neogeo.zip` |
| Switch | Add-on | `.nsp` `.xci` | [Install Eden](docs/eden.md) | — | See the Eden setup guide. |

Systems that share a file type are told apart by the disc itself, inside a `.chd` too. If retroZ can read the data track but can't identify the disc, it offers PC Engine CD first in the system chooser and remembers your answer ([changing it](docs/config.md#games)).

Extract GameCube, Wii, Wii U and PSP games before opening them. Keep the track files beside their cue sheet. BIOS files go in the BIOS folder (CONFIG → PATHS, by default `system/` in the data folder). CONFIG → BIOS shows which files were found and whether their checksums match.

### Bundled cores and licenses

The AppImage's cores are the unmodified Linux x86_64 builds from the [libretro buildbot stable 1.22.2 archive](https://buildbot.libretro.com/stable/1.22.2/linux/x86_64/). [`cores.lock.json`](cores.lock.json) pins the archive, every core and every license file by SHA-256, and [`tools/fetch-cores.py`](tools/fetch-cores.py) downloads and verifies them. The macOS app has the same cores from libretro's nightly builds, since there are no stable ones for Apple Silicon; `Contents/Resources/core-licenses/CORES.md` in the app names the builds it has.

| Core | License | Source |
|---|---|---|
| bsnes | GPL-3.0-or-later | [libretro/bsnes-libretro](https://github.com/libretro/bsnes-libretro) |
| snes9x | Snes9x license (non-commercial) | [libretro/snes9x](https://github.com/libretro/snes9x) |
| genesis_plus_gx | Genesis Plus GX license (non-commercial) | [libretro/Genesis-Plus-GX](https://github.com/libretro/Genesis-Plus-GX) |
| picodrive | PicoDrive license (non-commercial) | [libretro/picodrive](https://github.com/libretro/picodrive) |
| mednafen_pce | GPL-2.0 | [libretro/beetle-pce-libretro](https://github.com/libretro/beetle-pce-libretro) |
| mednafen_ngp | GPL-2.0 | [libretro/beetle-ngp-libretro](https://github.com/libretro/beetle-ngp-libretro) |
| mednafen_wswan | GPL-2.0 | [libretro/beetle-wswan-libretro](https://github.com/libretro/beetle-wswan-libretro) |
| mednafen_vb | GPL-2.0 | [libretro/beetle-vb-libretro](https://github.com/libretro/beetle-vb-libretro) |
| stella | GPL-2.0 | [libretro/stella](https://github.com/libretro/stella) |
| prosystem | GPL-2.0 | [libretro/prosystem-libretro](https://github.com/libretro/prosystem-libretro) |
| handy | Zlib | [libretro/libretro-handy](https://github.com/libretro/libretro-handy) |
| mesen | GPL-3.0 | [libretro/Mesen](https://github.com/libretro/Mesen) |
| gambatte | GPL-2.0 | [libretro/gambatte-libretro](https://github.com/libretro/gambatte-libretro) |
| mgba | MPL-2.0 | [libretro/mgba](https://github.com/libretro/mgba) |
| swanstation | GPL-3.0 | [libretro/swanstation](https://github.com/libretro/swanstation) |
| mupen64plus_next | GPL-2.0 | [libretro/mupen64plus-libretro-nx](https://github.com/libretro/mupen64plus-libretro-nx) |
| melondsds | GPL-3.0 | [JesseTG/melonds-ds](https://github.com/JesseTG/melonds-ds) |
| fbneo | FinalBurn Neo license (non-commercial) | [finalburnneo/FBNeo](https://github.com/finalburnneo/FBNeo) |

### Arcade controls and vertical games

Open each arcade set under its FBNeo ZIP filename. Bind **Coin**, **Start** and any
service or test inputs provided by the board in **CONFIG → INPUT**. **CONFIG → CORE
OPTS** shows DIP switches and the **Diagnostic Input** button combination for the
loaded board. **CONFIG → VIDEO → FILTERS → ARCADE PORTRAIT WINDOW** resizes the window
when you open a vertical game. Scanlines and shaders follow the orientation of the game.
See [BIOS placement and parent sets](docs/packaging.md#bundled-cores).

### SNES add-on cartridges

- Open a Sufami Turbo `.st` game with `STBIOS.bin` in the BIOS folder. While it is
  loaded, select a second `.st` in **GAME → LOAD** and press **CART B**.
- Open a Satellaview `.bs` game directly. Put `BS-X.bin` in the BIOS folder for games
  that need the Satellaview boot ROM.
- To play a Game Boy game with Super Game Boy borders and palettes, select it in
  **GAME → LOAD**, check **SUPER GAME BOY**, then load it. retroZ remembers that
  choice for this game. Put `SGB1.sfc` in the BIOS folder, or choose the Super Game Boy 2
  boot image in **CORE OPTS** and supply `SGB2.sfc`.

**CONFIG → BIOS** shows these files under Super Nintendo. Each cartridge uses the
same battery save it uses when played on its own.

### Where retroZ looks for cores

1. The CORES folder from CONFIG → PATHS (default `<data folder>/cores/`).
2. `<data folder>/cores/`, if the configured folder is different.
3. Bundled cores: `cores/` next to the executable, `../lib/retroz/cores/` when the executable is in a `bin/` folder (the AppImage), or `retroZ.app/Contents/PlugIns/cores/` on macOS.
4. On Linux, the system libretro folders: `/usr/lib/libretro`, `/usr/lib64/libretro`, `/usr/lib/x86_64-linux-gnu/libretro`, `/usr/local/lib/libretro` and the aarch64 equivalent.

So a core you install yourself always wins over a bundled one. `--core NAME|PATH` overrides the choice for one run.

## Installation

### Linux (AppImage)

One file with bundled cores. It runs on Ubuntu 22.04 and later, Debian 12, Fedora and Arch/CachyOS (CI runs it on each of them), and needs no installation and no `libfuse2`.

```bash
curl -LO https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-x86_64.AppImage
chmod +x retroZ-continuous-x86_64.AppImage
./retroZ-continuous-x86_64.AppImage
```

To check the download, compare it with the `.sha256` file published next to it:

```bash
curl -LO https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-x86_64.AppImage.sha256
sha256sum -c retroZ-continuous-x86_64.AppImage.sha256
```

- `continuous` is rebuilt from `main` on every push. Tagged releases (`vX.Y.Z`) will appear on the [releases page](https://github.com/s4njee/retroZ/releases).
- For a menu entry and file associations, use an AppImage integration tool such as [Gear Lever](https://flathub.org/apps/it.mijorus.gearlever) or AppImageLauncher. The image contains a `.desktop` file with MIME types for ROM files.
- Without FUSE (some containers and sandboxes), run it with `--appimage-extract-and-run`.
- Nintendo DS games need the system's `libOpenGL.so.0`. If it's missing, install `libopengl0` (Ubuntu, Debian) or `libglvnd-opengl` (Fedora).
- More cores: put any `*_libretro.so` in `~/.local/share/retroZ/retroZ/cores/`, or install your distribution's packages (on Arch: `libretro-snes9x`, `libretro-mesen`, `libretro-beetle-psx-hw`, …).

### macOS (Apple Silicon)

A `.zip` with `retroZ.app`, which has the default cores built in, for macOS 13.3 and later:

1. Download [retroZ-continuous-macos-arm64.zip](https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-macos-arm64.zip), unpack it and move `retroZ.app` to your Applications folder.
2. Open it. macOS says that it can't check the app, because retroZ isn't notarized by Apple yet. Choose **Done**, then go to **System Settings → Privacy & Security** and choose **Open Anyway**. This is needed once.

To check the download, compare it with the `.sha256` file published next to it:

```bash
curl -LO https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-macos-arm64.zip.sha256
shasum -a 256 -c retroZ-continuous-macos-arm64.zip.sha256
```

On an Intel Mac, [build from source](#building-from-source).

### Windows

A package is planned (a portable `.zip`, see [M8](plan.md)). Until then, [build from source](#building-from-source) and put cores in the `cores/` folder next to `retroz.exe`, or in the data folder. Cores for every platform are on the [libretro buildbot](https://buildbot.libretro.com/stable/).

## Getting started

```bash
retroz                       # opens the library
retroz "Chrono Trigger.sfc"  # boots straight into the game
```

1. **Add your games.** Choose **Add folder…** and pick the folder you keep them in. retroZ sorts them by console and leaves the files where they are. A folder for each console, such as `roms/snes`, needs no guessing. Pictures, videos and names that Skyscraper saved next to the games are used, and if you have [Skyscraper installed](docs/config.md#skyscraper), **Settings… → Get pictures and videos…** runs it for you. You can also drop a ROM onto the window.
2. **Play.** Double-click a game, or move with the arrows and press Enter. Typing a letter jumps to it, Ctrl+F searches, Ctrl+D marks a favourite, and Ctrl+Up and Ctrl+Down change the console (Cmd on macOS). Player 1's default keys are ZSNES's: arrows, Enter (Start), Right Shift (Select), X/Z/S/A for A/B/X/Y, D/C for L/R. Gamepads work immediately. Alt+Enter (Ctrl+Cmd+F on macOS) toggles fullscreen.
3. **Esc** pauses the game and opens a menu to resume, save or load a state, reset, or go back to the library, which keeps the game paused until you close it.
4. **Configure** in **Classic menus**, ZSNES's own GUI, under CONFIG: INPUT for bindings, VIDEO for size and filters, SOUND, PATHS for folders, CORE OPTS for the running core's options, BIOS for PlayStation and GBA BIOS files. Esc goes back.

With `[gui] frontend=zsnes` in `retroz.cfg`, retroZ starts in the ZSNES GUI instead, with **LOAD GAME** open in the folder you last used, and Esc opens the GUI over the game.

### Command line

```text
retroz [options] [rom]

  -h, --help            Show help and exit
      --version         Show the version and exit
  -v, --verbose         Enable debug logging
      --core NAME|PATH  Use this libretro core instead of choosing one
      --save-dir DIR    Store battery saves in DIR
      --frames N        Run N frames, then exit
      --headless        Run without a window or sound (needs a ROM and --frames)
      --hash            Print hashes of the last frame and the audio on exit
```

`--headless --frames N --hash` makes runs scriptable: CI uses it to check that cores load and that output is deterministic.

## Keyboard and gamepad

### In the GUI

| Key | Action |
|---|---|
| Esc | In game: pause and open the menu. In the classic menus: close the front window, or go back when none is open |
| Arrows | Move through menus and lists; Left/Right switch menus |
| Enter | Choose the highlighted item |
| G, C, H, N, M, R | Open GAME, CONFIG, CHEAT, NETPLAY, MISC or the recent-games list (while a menu is open) |
| Underlined letters | Toggle that setting, as in ZSNES |
| Tab | Next tab (INPUT's players, VIDEO's MODES/FILTERS) |
| Gamepad | D-pad moves, A chooses, B goes back, L/R page up and down |

### In game (ZSNES defaults)

| Key | Action |
|---|---|
| F2 / F4 | Save / load the current state slot |
| F3 | Pick a state slot (1–0, arrows, Up/Down for the slot level) |
| ` (backquote) | Fast-forward while held |
| P | Pause |
| 6 | Panic: back to normal speed |
| Alt+Enter | Fullscreen |
| Mouse (Nintendo DS) | The left button on the bottom screen touches it (with SWAP L/R MBUTTONS, the right one) |

Rewind, slow motion, frame advance, snapshots, the FPS counter, the clock, volume, gamma and disc control can all be bound under CONFIG → SAVES, SPEED and MISC → MISC KEYS. Every shortcut and its message is listed in [docs/zsnes-reference/hotkeys.md](docs/zsnes-reference/hotkeys.md); default bindings for each system are in [docs/input.md](docs/input.md).

## Video filters and display

<img src="docs/screenshots/filters.png" alt="The same frame of Chrono Trigger with no filter, 2xSaI, HQ4x, NTSC and 50% scanlines">

All of ZSNES's filters are reimplemented as GLSL 3.30 shaders (4.10 on macOS) that run on the native game image before it is scaled to the window:

| Filter | Notes |
|---|---|
| 2xSaI, Super 2xSaI, Super Eagle | Derek Liauw Kie Fa's decision trees at 2×, checked against a scalar reference |
| HQ2x, HQ3x, HQ4x | Maxim Stepin's rule tables, using ZSNES's RGB565 color comparison |
| NTSC | Shay Green's snes_ntsc 0.2.2 kernels (the same library ZSNES used), sampled in a shader |
| Scanlines | 25%, 50% or full, as in ZSNES's blitter |
| Grayscale, gamma | Levels 0–15, with shortcuts |
| Bilinear | Smooth final scaling |

Display modes are 1×–6× native windows and ratio-preserving or stretched fullscreen. SNES and NES use 4:3 aspect correction (toggle **USE 4:3 RATIO**); handhelds use square pixels with integer scaling by default. Filters can apply to the GUI as well (FILTERED GUI), the way ZSNES drew it. Details: [docs/config.md](docs/config.md#video) and [docs/zsnes-reference/video-filters.md](docs/zsnes-reference/video-filters.md).

RetroArch `.slangp` presets are available under **VIDEO → SHADER**, including a starter set
with CRT-Royale, LCD3x, xBRZ and ScaleFX. See the [shader preset guide](docs/shaders.md) for
the optional runtime, tuning and saved overrides.

## Patches (translations and hacks)

Put the patch next to the game with the same name, and load the game as usual:

```text
Mother 3 (Japan).gba
Mother 3 (Japan).ups      <- applied when the game loads
```

retroZ applies IPS, UPS and BPS patches in memory; the game file is never changed. If there are several, BPS is used first, then UPS, then IPS. A game in a `.zip` or `.7z` can have its patch next to the archive (named after the archive or after the game inside it) or inside the archive next to the game. A message when the game starts says whether the patch was applied. UPS and BPS patches carry the checksum of the ROM they were made for, so a patch for a different version of the game is refused, and the game loads unpatched ("BPS PATCH IS FOR ANOTHER ROM."); IPS patches can't be checked this way. A UPS or BPS patch made for a SNES ROM without a 512-byte copier header also applies to a dump that has one. Disc images aren't patched.

Turn it off with CONFIG → OPTIONS → ENABLE IPS AUTO-PATCHING (named as in ZSNES, though it covers all three formats).

## Savestates, rewind and cheats

- **Savestates.** F2 saves and F4 loads the current slot; F3 opens the picker with thumbnails. There are 100 slots per game, in ten levels of ten, named as in ZSNES (`.zst`, `.zs1`…`.zs9`, `.z10`…`.z99`), plus an automatic state (`.zss`) when AUTO STATE SAVE/LOAD is on. GAME → SAVE STATE, OPEN STATE and PICK STATE do the same from the GUI. States carry a thumbnail, a timestamp and the core version.
- **Rewind.** Bind a rewind key under CONFIG → SAVES; retroZ then keeps a state every few frames (ZSNES's REWIND interval) and steps back one per press.
- **Speed.** Fast-forward and slow motion (held or toggled, with ZSNES's ratios), ZSNES's 59 emulation speeds, pause and frame advance.
- **Cheats.** CHEAT → ADD CODE takes each system's usual codes (Game Genie and PAR on SNES; Game Genie, PAR and RAM codes on NES; Game Genie and GameShark on Game Boy; GameShark, Action Replay and CodeBreaker on GBA; GameShark on PlayStation and N64) and refuses a mistyped one. CHEAT → SEARCH is ZSNES's RAM search (exact value or comparative, 1–4 bytes, decimal or hex) over the system's RAM, with its own addresses and the matching code; found addresses become cheats. Cheats are saved per game as RetroArch-format `.cht` files, and ZSNES's binary cheat files load too. **[How to use cheats](docs/cheats.md)**: a step-by-step guide with screenshots, from typing a code to finding your own with CHEAT SEARCH.

## Files and folders

Everything retroZ writes goes in one per-user data folder:

| OS | Data folder |
|---|---|
| Linux | `~/.local/share/retroZ/retroZ/` |
| Windows | `%APPDATA%\retroZ\retroZ\` |
| macOS | `~/Library/Application Support/retroZ/retroZ/` |

| Path | Contents |
|---|---|
| `retroz.cfg` | Settings (written on exit and by MISC → SAVE CFG) |
| `shaders/` | Starter presets, personal presets, and saved tuning overrides |
| `history.txt` | When and how long each game was played, and favourites |
| `library.idx` | The library's list of games. Deleting it only costs a new search |
| `retroz.log` | Log of the last run |
| `saves/` | Battery saves, savestates and cheats; NES and handheld battery saves in `nes/`, `gb/`, `gbc/`, `gba/` subfolders |
| `games/` | Per-game input bindings |
| `system/` | BIOS files |
| `cores/` | Cores you installed |
| `screenshots/` | Snapshots |

CONFIG → PATHS moves the saves, states, snapshots, BIOS and cores folders. Every setting is documented in [docs/config.md](docs/config.md).

## Tech stack

| Area | Technology |
|---|---|
| Language | C++20 (GCC 13+, Clang 17+, MSVC 2022, Xcode 15+), about 12,000 lines in `src/` |
| Window, input, audio | [SDL3](https://libsdl.org/) 3.4: windowing, keyboard, gamepads (with rumble), audio streams |
| Graphics | OpenGL 3.3 core (4.1 core on macOS), loaded with a generated [glad2](https://github.com/Dav1dde/glad) loader; GLSL shaders embedded into the binary at build time |
| Emulation | The [libretro API](https://github.com/libretro/libretro-common) (`libretro.h`), cores loaded with `dlopen`/`LoadLibrary`, including hardware-render, disc-control, rumble, core-options v2 and message interfaces |
| GUI | ZSNES 1.51's GUI ported to C++: a 256×224 8-bit indexed canvas, ZSNES's palette and data tables (extracted from its source by [`tools/extract-zsnes-assets.py`](tools/extract-zsnes-assets.py)), uploaded as a texture each frame |
| Archives | [miniz](https://github.com/richgel999/miniz) 3.1 for `.zip` ROMs and PNG output; the [LZMA SDK](https://github.com/ip7z/7zip) 26.00 for `.7z` ROMs |
| Disc images | [libchdr](https://github.com/rtissera/libchdr), to see which system a `.chd` is for |
| NTSC filter | [snes_ntsc](https://github.com/xyproto/zsnes/tree/1da57809be7753d0344524841143ab4e9a18cbae/src/video/snes_ntsc) 0.2.2 by Shay Green |
| Build | CMake 3.25+ presets with Ninja; universal (arm64 + x86_64) binaries on macOS |
| Tests | [doctest](https://github.com/doctest/doctest) (254 test cases), golden-image GUI tests, OpenGL tests under Xvfb with Mesa llvmpipe, and a small deterministic libretro test core |
| Code quality | clang-format 23 and clang-tidy in CI; AddressSanitizer and UBSan builds |
| CI | GitHub Actions: Linux (GCC, Clang, ASan+UBSan), Windows (MSVC) and macOS (universal) on every push |
| Packaging | AppImage (type 2 static runtime, zstd squashfs), built in an Ubuntu 22.04 container with SDL3 and libstdc++ linked statically; cores pinned by SHA-256 |

## Architecture

```mermaid
flowchart LR
    subgraph app["app/"]
        App["App<br/>main loop, pacing"]
        InGame["InGame<br/>hotkeys, states, speed"]
    end
    subgraph emu["emu/ + libretro/"]
        Session["Session<br/>libretro callbacks"]
        CoreHost["CoreHost<br/>dlopen, symbols"]
        Core[("libretro core<br/>.so / .dll / .dylib")]
    end
    subgraph video["video/"]
        HwRenderer["HwRenderer<br/>core GL context + FBO"]
        Filters["FilterPipeline<br/>SaI, HQx, NTSC, scanlines"]
        Presenter["Presenter<br/>viewport, overlay"]
    end
    subgraph gui["gui/"]
        Gui["Gui + screens<br/>ZSNES windows, menus"]
        Canvas["Canvas<br/>256×224 indexed"]
        Osd["Osd<br/>messages, slot picker"]
    end
    Input["input/<br/>InputManager, Hotkeys"]
    Audio["audio/<br/>AudioOutput, rate control"]

    App --> Session --> CoreHost --> Core
    Core -- "software frame" --> Session
    Core -- "GL frame" --> HwRenderer
    Session --> Filters --> Presenter
    HwRenderer --> Filters
    Core -- samples --> Audio
    Input --> Session
    Input --> InGame
    App --> Gui --> Canvas --> Presenter
    InGame --> Osd --> Presenter
```

| Folder | Responsibility |
|---|---|
| `src/app/` | Startup, the main loop and frame pacing, command line, and in-game behavior (hotkeys, slots, rewind, speed, cheats, discs) |
| `src/libretro/` | Loading a core, resolving its symbols, core options |
| `src/emu/` | A running game: the libretro callbacks, content loading (zip, 7z, cue sheets), battery saves, savestates, rewind, snapshots, cheats |
| `src/video/` | Software and hardware frames, the shader filter pipeline, viewport math and presentation |
| `src/gui/` | The ZSNES GUI: canvas, palette, effects, menus, windows (`screens/`) and on-screen messages |
| `src/library/` | The library: finding games, running Skyscraper, its lists and pictures, play history, and its screens (`ui/`) |
| `src/input/` | Keyboard and gamepad bindings, analog shaping, rumble, hotkeys |
| `src/audio/` | SDL audio output with dynamic rate control |
| `src/config/` | `retroz.cfg` reading and writing |
| `src/systems/` | The system table, ROM header detection, the BIOS manifest |
| `src/platform/` | Everything OS-specific: folders, library extensions, core search paths |
| `src/util/` | Files, logging, PNG, MD5, hashing |
| `shaders/` | GLSL filter shaders and HQx tables, embedded into the executable |
| `assets/zsnes/` | Data tables extracted from ZSNES 1.51 (font, icons, pointer, snow) |

Hardware-rendered cores get their own OpenGL context, shared with the frontend's, and render into a framebuffer with depth and stencil. Each frame is copied into a texture (flipped if the core draws bottom-up) and goes through the same filter pipeline as software frames. [docs/hw-render.md](docs/hw-render.md) describes the details.

## Building from source

You need a C++20 compiler (GCC 13+, Clang 17+, MSVC 2022 or Xcode 15+), CMake 3.25+, Ninja and git. SDL3 is used from your system if CMake finds it (`pacman -S sdl3`, `brew install sdl3`); otherwise it is downloaded and built automatically.

### Linux

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
./build/linux-debug/retroz
```

Building SDL3 from source needs its development packages. On Debian or Ubuntu:

```bash
sudo apt install ninja-build libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev libgles2-mesa-dev libdrm-dev libgbm-dev
```

### Windows

From a "Developer PowerShell for VS 2022" or "x64 Native Tools" prompt, so `cl` is on the PATH:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
.\build\windows-debug\retroz.exe
```

### macOS

```bash
brew install ninja
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug
./build/macos-debug/retroz
```

To make the app, with its icon, run this. The app is `out/retroZ.app`; `--open` also starts it.

```bash
./build.sh
```

Cores in `build/macos-cores/` go into the app; others are found in your retroZ data folder. Run it
again after a change: it rebuilds only what changed and replaces its last app. The first run also
downloads FFmpeg's source and builds the part that plays the library's videos; without it, the
library shows pictures.

Or take the steps yourself, for an app with no bundled cores:

```bash
cmake --preset macos-release -DRETROZ_FETCH_SDL3=ON
cmake --build --preset macos-release
packaging/macos/build-app.sh build/macos-release out/retroZ.app
```

The script signs the app for local use and leaves any existing app untouched. Copy it to
`~/Applications` to use it with the cores already installed in your retroZ data folder.

### Dolphin's source

GameCube and Wii support comes from Dolphin, whose source is a git submodule at
`cores/dolphin/source`, pinned to a Dolphin release. Building retroZ doesn't need it, and a
plain clone doesn't download it. To install it from a checkout:

```bash
python3 tools/install-dolphin.py
```

The script fetches the pinned source (shallow, about 220 MB with its bundled libraries) and
builds the libretro core with Dolphin's own CMake. It needs git, CMake 3.25+, Ninja and a
C++23 compiler, and says what's missing. It then installs the core and Dolphin's data into
your retroZ core folder. Run it again after a `git pull` that moves the pin. `--check` says
whether the installed core matches the checkout, and `--uninstall` removes it.

GameCube and Wii games are drawn with OpenGL or, on macOS, with Vulkan. **On a Mac, install
MoltenVK** (`brew install molten-vk`): retroZ then uses Vulkan by itself. Metroid Prime is too
slow with OpenGL there. **CONFIG → VIDEO → 3D** lists Dolphin's video settings:

- **PRESET** sets several at once: DEFAULT, FAST, BALANCED or BEST. Every setting can still be
  changed on its own.
- A yellow **\*** marks a change that Dolphin only reads when a game starts. **APPLY** loads the
  game again and goes on from the same place.
- If a game runs too slowly, turn down RESOLUTION first.

Every other option of the core is in CONFIG → CORE OPTS.

The installer and homebrew smoke tests have been verified on Linux and Apple Silicon macOS.
Windows and Intel Macs are still unverified ([plan](docs/dolphin-plan.md), E12.3). To move
the pin to another Dolphin release, see
[cores/dolphin/UPDATING.md](cores/dolphin/UPDATING.md).

### Wii U with Cemu

[Cemu](https://cemu.info)'s [libretro core](https://github.com/WizzardSK/cemu-libretro) runs Wii U
games inside retroZ. It is new and changes often: libretro builds it every night and keeps only
the latest build, so there is no version to pin. The installer fetches that build; run it again to
update. It works on macOS; on Linux and Windows retroZ hasn't been tried with it.

```bash
python3 tools/install-cemu.py
```

On macOS the core also needs MoltenVK and libusb:

```bash
brew install molten-vk libusb
```

Open one of these from **Load Game**:

- **`.wua`**, Cemu's own archive: the simplest, and it needs no key.
- **A folder dumped from your console**, with `code`, `content` and `meta` in it: open the `.rpx`
  file in `code`. retroZ calls the game by the folder's name.
- **`.wux` or `.wud`**, a disc image: it is encrypted, so it needs its key, either beside it as
  `<name of the image>.key` or as a line in `Cemu/keys.txt` in the BIOS folder.
- **`.tmd`**, the `title.tmd` of an installed title.

The mouse is the GamePad's touch screen, and
[the GamePad's picture can be shown](docs/input.md#wii-u) instead of the TV's or beside it. The
resolution is in **CONFIG → VIDEO → 3D** and Cemu's other settings are in **CORE OPTS**. The core
has no save states, so those, rewind and the cheat menus don't work; the games' own saves do.

### PSP with PPSSPP

Install the pinned [PPSSPP](https://github.com/hrydgard/ppsspp) core and its matching assets
from this checkout on Linux or macOS:

```bash
python3 tools/install-ppsspp.py
```

Open a PSP game from **Load Game**. It runs inside retroZ and needs no PSP BIOS.
See [PPSSPP setup and verification](docs/ppsspp.md) for build dependencies, saves and the smoke test.

### Eden on Linux and Apple Silicon macOS

[Eden](https://git.eden-emu.dev/eden-emu/eden) is a standalone Nintendo Switch emulator.
Unlike Dolphin, it is not a libretro core. retroZ launches it in a separate window. Its source
is an optional top-level git submodule at `eden/` and is not bundled with retroZ.

Install [Eden's build dependencies](https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/Deps.md),
then run this from your retroZ checkout:

```bash
python3 tools/install-eden.py
retroz /path/to/game.nro
```

The installer fetches the revision pinned by this checkout and builds it under `build/eden/`.
It installs under `~/.local` on Linux and as `~/Applications/eden.app` on macOS, without
`sudo`. For the Mac build, use native Apple Silicon Python, Xcode's macOS SDK, and Homebrew
LLVM and Qt Charts. Use `--install-to DIR` to choose another location, `--build-dir DIR` to
move the build tree, or `--jobs N` to limit parallel builds. Use `--fetch-only` to initialize
the submodule without building it. Run the installer again after a `git pull` that updates
the Eden pin. A normal retroZ build does not fetch or build Eden.

Open an `.xci`, `.nsp` or `.nro` from LOAD GAME, recent games, drag and drop, or the command
line. retroZ looks for `~/.local/bin/eden` on Linux and `eden.app` in your Applications folder
on macOS. See [Eden configuration](docs/config.md#eden) for the full search order and custom
paths. Close Eden to return to retroZ. If
you had a libretro game loaded, it is still there, paused. Unzip archives before opening
their contents. retroZ's overlay, filters, input bindings, savestates, and headless tools
don't apply to Eden.

Eden handles any keys and firmware a title needs, along with its own controller settings and
saves. Its normal folders are `~/.config/eden` and `~/.local/share/eden` (or the matching
XDG locations). Configure Eden in its own window. See [Eden maintenance](docs/eden.md) for the
pin update and smoke-test commands and [M13](plan-eden.md) for the integration plan.

### Presets

| Preset | What it builds |
|---|---|
| `linux-debug`, `linux-release` | GCC debug / release-with-debug-info |
| `linux-clang-debug` | Clang debug; also produces `compile_commands.json` for clang-tidy |
| `linux-asan` | Clang with AddressSanitizer and UBSan |
| `linux-package` | The AppImage build: Release, SDL3 built in, static libstdc++ |
| `windows-debug`, `windows-release` | MSVC |
| `macos-debug`, `macos-release` | Universal arm64 + x86_64 |

### The AppImage

CI builds the AppImage in a clean Ubuntu 22.04 container. The same script runs locally with Docker:

```bash
docker run --init --rm -v "$PWD:/src:ro" -v "$PWD/build/appimage:/out" -e HOST_UID=$(id -u) ubuntu:22.04 /src/packaging/linux/build-in-container.sh /out
```

It builds and tests the `linux-package` preset, fetches and verifies the cores, assembles the image and smoke-tests it with tiny self-made ROMs. See [docs/packaging.md](docs/packaging.md).

## Testing and development

```bash
ctest --preset linux-debug                                   # everything
./build/linux-debug/tests/retroz_tests -tc='golden*'          # GUI golden images only
RETROZ_UPDATE_GOLDEN=1 ./build/linux-debug/tests/retroz_tests -tc='golden*'   # accept intended changes
```

- **Unit tests** (doctest) cover the GUI screens, configuration, input, savestates, cheats, content loading, BIOS checks, viewport math and more.
- **Golden images** in [`tests/golden/`](tests/golden) cover menus, windows, widgets, effects and fonts (54 images), compared pixel for pixel. Mismatches are written to `build/<preset>/tests/golden-actual/` and uploaded by CI.
- **OpenGL tests** (`retroz_gl_tests`) run the filters and hardware rendering on a real GL context, using Mesa llvmpipe under Xvfb in CI. They skip with code 77 where no GL 3.3 driver exists.
- **[`tests/testcore/`](tests/testcore)** is a small deterministic libretro core (plus a GL variant), so core loading, savestates, cheats, discs and hardware rendering are tested without real emulators.
- **[`tests/testskyscraper/`](tests/testskyscraper)** prints what Skyscraper prints, so getting pictures and videos is tested without Skyscraper or a network.
- **Formatting and lint:** `clang-format` 23.1.4 (`pipx install clang-format==23.1.4`) is enforced in CI; `clang-tidy -p build/linux-clang-debug` uses the baseline in `.clang-tidy`.
- OS-specific code lives only in `src/platform/`. Third-party code and its provenance: [third_party/README.md](third_party/README.md).

## Roadmap

| | Milestone | State |
|---|---|---|
| M0 | Foundation: CMake, CI on three OSes, SDL3 window | Done |
| M1 | First light: SNES with video, audio, input, battery saves | Done |
| M2 | ZSNES GUI engine: canvas, font, palette, widgets, pointer | Done |
| M3 | ZSNES menus and the LOAD GAME window | Done |
| M4 | NES, Game Boy, Game Boy Color and GBA | Done |
| M5 | Savestates, hotkeys, messages, rewind, cheats | Done |
| M6 | Video filters and display modes | Done |
| M7 | PlayStation and Nintendo 64: hardware rendering, BIOS, discs, analog, rumble | Built; verification with real cores open |
| M8 | Packaging: Linux AppImage, Windows zip, signed macOS app, release automation | Linux done; Windows and macOS next |
| M9 | Fidelity audit against ZSNES, performance, v1.0 | Planned |
| M10 | Nintendo DS: melonDS DS, touchscreen, BIOS, cheats | Done on Linux |

The full plan, with every story and its acceptance criteria, is in [plan.md](plan.md).

## Documentation

| Document | Topic |
|---|---|
| [docs/config.md](docs/config.md) | Every `retroz.cfg` setting |
| [docs/input.md](docs/input.md) | Default controls for each system |
| [docs/cheats.md](docs/cheats.md) | How to use cheats: entering codes, CHEAT SEARCH, formats per system (with screenshots) |
| [docs/backlog.md](docs/backlog.md) | Quality-of-life backlog |
| [backlog.md](backlog.md) | Shipping backlog: what is left before a release anyone can download |
| [expansion-backlog.md](expansion-backlog.md) | Expansion backlog: more systems, platforms and frontend features |
| [docs/hw-render.md](docs/hw-render.md) | How hardware-rendered cores are hosted |
| [docs/packaging.md](docs/packaging.md) | The AppImage, bundled cores, CI and releases |
| [docs/zsnes-reference/gui.md](docs/zsnes-reference/gui.md) | How the GUI port maps to ZSNES's source |
| [docs/zsnes-reference/input.md](docs/zsnes-reference/input.md) | ZSNES's default keys and GUI navigation |
| [docs/zsnes-reference/hotkeys.md](docs/zsnes-reference/hotkeys.md) | Every in-game shortcut |
| [docs/zsnes-reference/video-filters.md](docs/zsnes-reference/video-filters.md) | Filter implementation and verification |
| [docs/zsnes-reference/divergences.md](docs/zsnes-reference/divergences.md) | Where retroZ differs from ZSNES, and why |
| [shaders/README.md](shaders/README.md) | Shader sources and references |

## Credits and license

- **ZSNES 1.51** by the ZSNES Team (zsKnight, _Demo_, pagefault, Nach and contributors). retroZ's GUI is a port of its code and data. [Provenance](assets/zsnes/PROVENANCE.md).
- **libretro** and the authors of every core, who do the actual emulation.
- **SDL**, **miniz**, **libchdr** (Romain Tisserand and the MAME team; with zstd, zlib and dr_flac), the **LZMA SDK** (Igor Pavlov), **pugixml** (Arseny Kapoulkine), **FFmpeg** (its contributors; it plays the library's videos), **glad**, **doctest**, **snes_ntsc** (Shay Green), the **2xSaI** (Derek Liauw Kie Fa) and **HQx** (Maxim Stepin) algorithms.

retroZ's own code is GPL-2.0-or-later. The ZSNES-derived GUI code in `src/gui/` and the data in `assets/zsnes/` are GPL-2.0-only, like ZSNES, so retroZ as built is distributed under the GPL version 2. See [LICENSE](LICENSE). Bundled cores keep their own licenses, listed [above](#bundled-cores-and-licenses) and shipped inside the AppImage.

retroZ does not include or download any games. Screenshots show Chrono Trigger (© 1995 Square) and GoldenEye 007 (© 2010 Activision) for illustration.
