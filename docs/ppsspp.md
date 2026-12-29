# PPSSPP setup and verification

retroZ uses PPSSPP's libretro core for PlayStation Portable games. It is optional and not
bundled. The `cores/ppsspp/source` submodule pins PPSSPP v1.20.4, and the installer builds
the core and installs the assets from that same revision. It does not install a PSP BIOS.

## Build and install

Use Git, Python 3, CMake, Ninja and a C/C++ compiler. On Linux, install the OpenGL development
libraries (for example, `libgl-dev` on Debian or Ubuntu). On macOS, use the Xcode command-line
tools and native Python and build tools. The pinned source includes its FFmpeg libraries.

```bash
python3 tools/install-ppsspp.py --jobs 8
```

On Windows x64, install the C++ workload from Visual Studio 2022 or Build Tools,
then open **x64 Native Tools Command Prompt for VS 2022** at the retroZ checkout.
Run the same installer with Windows Python.

```powershell
python .\tools\install-ppsspp.py --jobs 8
```

The default destination is retroZ's user `cores` folder. Use `--install-to CORE_DIR` for a
separate test location or `--fetch-only` to initialize the source without building.
On Windows the default is `%APPDATA%\retroZ\retroZ\cores`. On first load, retroZ
mirrors the matching `PPSSPP` assets into the configured BIOS directory.
PPSSPP stores Memory Stick data in the PSP save directory, normally `saves/psp`.
Use PPSSPP's own CWCheat files for native cheats.

## File selection

- A PSP disc is recognized by its ISO 9660 system identifier or its root directory, in an
  `.iso` or a `.chd`. PS1, GameCube and Wii ISO routing stays in place. retroZ asks about a disc
  that shows neither.
- PSP and PSone Classics EBOOTs both use `.pbp`. retroZ uses the PBP metadata to identify PSP
  games and leaves PSone Classics or unrecognized PBP files with the PS1 core.
- `.cso`, `.prx` and MIPS homebrew `.elf` files route to PPSSPP. Use
  `retroz --core ppsspp /path/to/game` for a file whose header is ambiguous.
- Extract PSP games before loading them. A normal desktop session is needed for the OpenGL
  backend. No bundled cores, firmware or games are changed by the installer.

## Smoke test

```bash
python3 packaging/ppsspp-smoke-test.py /path/to/retroz /path/to/cores
```

On macOS the first argument may also be a `.app`. On Linux, use Xvfb if no desktop display
is available. On Windows, run this from an active desktop session.

```powershell
python .\packaging\ppsspp-smoke-test.py .\build\windows-release\retroz.exe `
    "$env:APPDATA\retroZ\retroZ\cores"
```

The test generates a PSP homebrew ELF, runs it through PPSSPP for 120 frames,
checks a boot message printed by the guest, and verifies that the assets and PSP save
directory are in use. It uses a temporary profile and doesn't need a commercial game.

## Remove the core on Windows

Close retroZ, then move `ppsspp_libretro.dll`, `ppsspp_libretro.json` and the adjacent
`PPSSPP` folder out of the core directory. Use the directory passed to `--install-to`
if you installed the core there. Leave the mirrored BIOS files and `saves\psp` in
the player data folder to keep any personal assets and Memory Stick saves.
Reopen a PSP game to verify that retroZ reports the missing core. Restore all
three entries together to use the same core and assets again.
