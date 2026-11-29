# retroZ

A cross-platform libretro frontend that looks and behaves like ZSNES, for NES, SNES, Game Boy, Game Boy Color, Game Boy Advance, PlayStation and Nintendo 64.

> **Status:** early development. Milestone M0 (foundation) is in place: the app opens an empty window. ROM loading arrives in M1. See [plan.md](plan.md) for the full roadmap.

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

## Usage

```
retroz [options] [rom]

  -h, --help            Show help and exit
      --version         Show the version and exit
  -v, --verbose         Enable debug logging
      --smoke-frames N  Render N frames, then exit (for testing)
```

The log file is written to the per-user data directory:

| OS | Location |
|---|---|
| Linux | `~/.local/share/retroZ/retroZ/retroz.log` |
| Windows | `%APPDATA%\retroZ\retroZ\retroz.log` |
| macOS | `~/Library/Application Support/retroZ/retroZ/retroz.log` |

## Development

- Formatting: `clang-format` 23.1.4 (`pipx install clang-format==23.1.4`). CI rejects unformatted code.
- Static analysis: `clang-tidy -p build/linux-clang-debug src/**/*.cpp`, using the baseline in `.clang-tidy`.
- Everything OS-specific lives in `src/platform/`.
- Third-party code and its provenance: [third_party/README.md](third_party/README.md).

## License

GPL-2.0-or-later. See [LICENSE](LICENSE). This allows ZSNES-derived GUI assets (GPLv2) to be used in later milestones.
