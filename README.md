# retroZ

A cross-platform libretro frontend that looks and behaves like ZSNES, for NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, PlayStation and Nintendo 64.

> **Status:** retroZ plays NES, SNES, Game Boy, Game Boy Color and Game Boy Advance games with sound, keyboard and gamepad input, and battery saves (M4). It supports savestates, in-game shortcuts, rewind, snapshots and cheats (M5), plus video filters and native-size display presets (M6). Hardware-rendered PlayStation and Nintendo 64 cores run in their own OpenGL context, with BIOS checks, disc swapping, analog sticks and rumble (M7, in progress: not yet verified with the real cores). Esc opens the GUI over the paused game. [Project plan](plan.md)

## Download

**Linux:** a single-file AppImage with the default cores built in. The latest development build is the [continuous prerelease](https://github.com/s4njee/retroZ/releases/tag/continuous):

```bash
chmod +x retroZ-continuous-x86_64.AppImage
./retroZ-continuous-x86_64.AppImage
```

It runs on Ubuntu 22.04+, Debian 12, Fedora and Arch. See [docs/packaging.md](docs/packaging.md). Windows and macOS packages are planned (M8).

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

Other presets: `linux-release`, `linux-clang-debug`, `linux-asan`, and `linux-package` (the AppImage build; see [docs/packaging.md](docs/packaging.md)).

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

retroZ runs games through libretro cores. Install a core for each system you want to play.

| System | ROM extensions | Cores in preference order |
|---|---|---|
| NES | `.nes`, `.fds`, `.unf`, `.unif` | `mesen`, `fceumm` |
| SNES | `.sfc`, `.smc`, `.fig`, `.swc`, `.bs`, `.st` | `snes9x`, `bsnes` |
| Game Boy | `.gb` | `gambatte`, `sameboy` |
| Game Boy Color | `.gbc`, `.cgb` | `gambatte`, `sameboy` |
| Game Boy Advance | `.gba` | `mgba` |

Within each folder, retroZ tries core names in the order shown above. It searches these folders in order.

1. The directory set under CONFIG → PATHS → CORES, which defaults to `<user data>/cores/`.
2. `<user data>/cores/` if the configured directory is different.
3. The `cores/` folder next to the executable or the macOS app’s bundled cores.
4. Standard Linux libretro folders such as `/usr/lib/libretro`.

On Arch/CachyOS, the packages are `libretro-mesen`, `libretro-snes9x`, `libretro-gambatte` and `libretro-mgba`. To install a downloaded core, extract the `*_libretro` library for your OS and CPU into one of the folders above. [Libretro buildbot](https://buildbot.libretro.com/nightly/)

## Usage

```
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

You can also drag a ROM onto the window. retroZ recognizes common ROM headers when the filename has an ambiguous extension such as `.bin`. It opens the first recognized ROM inside a `.zip`.

For NES, toggle **USE 4:3 RATIO** under CONFIG → VIDEO → FILTERS to switch between 4:3 and square-pixel integer scaling in ratio-preserving modes. The handheld systems default to centered integer scaling. Use CONFIG → CORE OPTIONS for Game Boy colorization in Gambatte. mGBA can use `gba_bios.bin` from the BIOS folder when present and its built-in BIOS emulation otherwise. [Gambatte options](https://docs.libretro.com/library/gambatte/#core-options), [mGBA BIOS options](https://docs.libretro.com/library/mgba/#bios)

CONFIG → VIDEO offers native 1×–6× window sizes and filters including bilinear interpolation, 2xSaI, Super 2xSaI, Super Eagle, HQ2x–HQ4x, NTSC, and scanlines. Use **Alt+Enter** or **Control+Command+F** on macOS to toggle borderless fullscreen. [Video settings](docs/config.md#video)

Started without a ROM, retroZ opens ZSNES's **LOAD GAME** window on the folder you last loaded from. Type the start of a name to jump to it, Enter or double-click to load; the arrow keys move, Left/Right switch between files and folders. The top-left arrow of the menu bar lists the last ten games.

**Esc** pauses the game and opens the ZSNES GUI with the GAME menu open; Esc again (or GAME → RUN) resumes. Use the mouse, or the arrow keys, Enter and ZSNES's letter hotkeys; a gamepad's d-pad, A and B work too. See [docs/zsnes-reference/input.md](docs/zsnes-reference/input.md) for every key, and [docs/zsnes-reference/divergences.md](docs/zsnes-reference/divergences.md) for where retroZ's windows differ from ZSNES's.

ZSNES's shortcuts work in game: F2 saves a state, F4 loads it, F3 picks the slot, ` fast-forwards and P pauses. The rest can be bound under CONFIG → SAVES, SPEED and MISC → MISC KEYS; see [docs/zsnes-reference/hotkeys.md](docs/zsnes-reference/hotkeys.md). Savestates go to the STATES folder as `<game>.zst`, `.zs1` and so on, snapshots to the SNAPSHOTS folder, and cheats to `<game>.cht` next to the battery save.

Change bindings under CONFIG → INPUT. Gamepads are assigned in the order they connect. [Default controls by system](docs/input.md)

Settings (`retroz.cfg`, written on exit and by MISC → SAVE CFG), logs, battery saves (`saves/`), BIOS files (`system/`), per-game input (`games/`) and user-installed cores (`cores/`) live in the per-user data directory. CONFIG → PATHS moves the saves, screenshots, BIOS and cores folders.

NES and handheld saves and per-game bindings use the `nes/`, `gb/`, `gbc/` and `gba/` subfolders inside `saves/` and `games/`. For example, a GBA game named `Demo.gba` writes `saves/gba/Demo.srm`. SNES saves and bindings use the root of `saves/` and `games/`.

If you played an NES or handheld game with `--core` before M4, move its existing `.srm` and per-game `.cfg` into the appropriate system folders to keep using them.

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
