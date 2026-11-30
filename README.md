# retroZ

A cross-platform libretro frontend that looks and behaves like ZSNES, for NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, PlayStation and Nintendo 64.

> **Status:** early development. `retroz game.sfc` plays SNES games through the Snes9x libretro core, with sound, keyboard/gamepad input and battery saves (M1). Esc opens the ZSNES GUI over the paused game, ported from the ZSNES 1.51 source (M2). The ZSNES windows behind the menus work (M3): LOAD GAME, the recent-games list, INPUT, OPTIONS, VIDEO, SOUND, PATHS, SAVES, SPEED, MISC KEYS, GUI OPTIONS and ABOUT, plus a CORE OPTIONS window; settings are kept in `retroz.cfg`. Savestates, cheats and hotkeys arrive in M5, video filters in M6; until then those items say so. See [plan.md](plan.md) for the roadmap.

## Building

You need a C++20 compiler (GCC 13+, Clang 17+, MSVC 2022, or Xcode 15+), CMake 3.25+, Ninja and git.

SDL3 is taken from your system if CMake can find it (e.g. `pacman -S sdl3`, `brew install sdl3`). Otherwise it is downloaded and built automatically.

### Linux

```bash
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug
./build/linux-debug/retroz
```

Other presets: `linux-release`, `linux-clang-debug`, `linux-asan`.

### Windows

Run these from a "Developer PowerShell for VS 2022" or "x64 Native Tools" prompt, so `cl` is on the PATH:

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

macOS presets build a universal (arm64 + x86_64) binary.

## Getting a core

retroZ runs games through [libretro](https://www.libretro.com/) cores. For SNES it looks for `snes9x_libretro` (then `bsnes_libretro`) in:

1. `<user data>/cores/`
2. a `cores/` folder next to the retroZ executable
3. on Linux, the system libretro folders (`/usr/lib/libretro`, ...)

On Arch/CachyOS: `sudo pacman -S libretro-snes9x`. Elsewhere, download the core for your OS from the [libretro buildbot](https://buildbot.libretro.com/nightly/) and unzip it into one of those folders.

## Usage

```
retroz [options] [rom]

  -h, --help            Show help and exit
      --version         Show the version and exit
  -v, --verbose         Enable debug logging
      --core PATH       Use this libretro core instead of choosing one
      --save-dir DIR    Store battery saves in DIR
      --frames N        Run N frames, then exit
      --headless        Run without a window or sound (needs a ROM and --frames)
      --hash            Print hashes of the last frame and the audio on exit
```

`.zip` files work too. You can also drag a ROM onto the window.

Started without a ROM, retroZ opens ZSNES's **LOAD GAME** window on the folder you last loaded from. Type the start of a name to jump to it, Enter or double-click to load; the arrow keys move, Left/Right switch between files and folders. The top-left arrow of the menu bar lists the last ten games.

**Esc** pauses the game and opens the ZSNES GUI with the GAME menu open; Esc again (or GAME → RUN) resumes. Use the mouse, or the arrow keys, Enter and ZSNES's letter hotkeys; a gamepad's d-pad, A and B work too. See [docs/zsnes-reference/input.md](docs/zsnes-reference/input.md) for every key, and [docs/zsnes-reference/divergences.md](docs/zsnes-reference/divergences.md) for where retroZ's windows differ from ZSNES's.

### Default controls (player 1)

| SNES | Keyboard | Gamepad (by position) |
|---|---|---|
| D-pad | Arrow keys | D-pad |
| A / B | X / Z | East / South |
| X / Y | S / A | North / West |
| L / R | D / C | Shoulders |
| Start / Select | Enter / Right Shift | Start / Back |

The keyboard layout is ZSNES 1.51's; change it in CONFIG → INPUT (click a box, then press a key or gamepad button; Esc clears it). Gamepads are assigned to players 1–5 in the order they're connected.

Settings (`retroz.cfg`, written on exit and by MISC → SAVE CFG), logs, battery saves (`saves/`), BIOS files (`system/`), per-game input (`games/`) and user-installed cores (`cores/`) live in the per-user data directory. CONFIG → PATHS moves the saves, screenshots, BIOS and cores folders.

| OS | Location |
|---|---|
| Linux | `~/.local/share/retroZ/retroZ/` |
| Windows | `%APPDATA%\retroZ\retroZ\` |
| macOS | `~/Library/Application Support/retroZ/retroZ/` |

## Development

- Formatting: `clang-format` 23.1.4 (`pipx install clang-format==23.1.4`). CI rejects unformatted code.
- Static analysis: `clang-tidy -p build/linux-clang-debug src/**/*.cpp`, using the baseline in `.clang-tidy`.
- Everything OS-specific lives in `src/platform/`.
- `tests/testcore/` is a tiny deterministic libretro core, so tests exercise real core loading without needing emulators installed.
- Third-party code and its provenance: [third_party/README.md](third_party/README.md).
- `src/gui/` is a port of the ZSNES 1.51 GUI; [docs/zsnes-reference/gui.md](docs/zsnes-reference/gui.md) explains how it maps to the original. Its data tables are generated by `tools/extract-zsnes-assets.py` ([provenance](assets/zsnes/PROVENANCE.md)).
- GUI rendering is covered by golden images in `tests/golden/`. After an intended visual change, regenerate them with `RETROZ_UPDATE_GOLDEN=1 ./build/linux-debug/tests/retroz_tests -tc='golden*'` and review the PNGs.

## License

retroZ's own code is GPL-2.0-or-later. The ZSNES-derived GUI code in `src/gui/` and the data in `assets/zsnes/` are GPL-2.0-only, like ZSNES itself, so retroZ as built is distributed under the GPL version 2. See [LICENSE](LICENSE) and [assets/zsnes/PROVENANCE.md](assets/zsnes/PROVENANCE.md).
