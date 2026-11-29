# retroZ

A cross-platform libretro frontend that looks and behaves like ZSNES, for NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, PlayStation and Nintendo 64.

> **Status:** early development. Milestone M1 is in place: `retroz game.sfc` plays SNES games through the Snes9x libretro core, with sound, keyboard/gamepad input and battery saves. There is no ZSNES GUI yet (that's M2). See [plan.md](plan.md) for the roadmap.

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

`.zip` files work too. You can also drag a ROM onto the window. Until the ZSNES GUI arrives, **Esc quits**.

### Default controls (player 1)

| SNES | Keyboard | Gamepad (by position) |
|---|---|---|
| D-pad | Arrow keys | D-pad |
| A / B | X / Z | East / South |
| X / Y | S / A | North / West |
| L / R | D / C | Shoulders |
| Start / Select | Enter / Right Shift | Start / Back |

The keyboard layout follows ZSNES's defaults (still to be verified against the ZSNES source). Gamepads are assigned to players 1–4 in the order they're connected.

Logs, battery saves (`saves/`), BIOS files (`system/`) and user-installed cores (`cores/`) live in the per-user data directory:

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

## License

GPL-2.0-or-later. See [LICENSE](LICENSE). This allows ZSNES-derived GUI assets (GPLv2) to be used in later milestones.
