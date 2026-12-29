# Build and play retroZ on Windows

## Install a tagged Windows build

Extract the Windows x64 ZIP into its own folder and open **retroZ Launcher.exe**.
For an optional installer build, run `retroZ-<version>-windows-x64-setup.exe` on
Windows 10 or 11 x64. It installs for the current user and adds **retroZ** to the
Start menu. Select the optional **Open with** task to offer retroZ for common
cartridge formats while keeping your current default apps.

Run a newer installer to upgrade. To remove the installed app, choose **retroZ**
in **Settings → Apps**. The installer and the normally launched ZIP use
`%APPDATA%\retroZ\retroZ` for settings, the library, saves, and user-installed
cores. Uninstalling keeps that folder. Both tagged downloads need a libretro core
for each system you want to play.
[Build an installer locally](docs/packaging.md#build-the-optional-windows-installer)

## Build the x64 executable

Install Git and Visual Studio 2022 or its standalone Build Tools. In the Visual Studio
Installer, select **Desktop development with C++** and include the MSVC x64 tools, a Windows
SDK, and **C++ CMake tools for Windows**. The build uses CMake 3.25 or later and Ninja. Install
Python 3.11 or later on `PATH` to run the repository's ROM generator and package checks.
[Microsoft's command-line build tools guide](https://learn.microsoft.com/en-us/cpp/build/building-on-the-command-line)

Open **x64 Native Tools Command Prompt for VS 2022**, then run `powershell` to use the commands
below with the x64 build environment. If you already have the checkout, start from its root.

```powershell
git clone https://github.com/s4njee/retroZ.git
cd retroZ
cmake --preset windows-debug
cmake --build --preset windows-debug
ctest --preset windows-debug
```

CMake fetches and builds the pinned SDL3 release if a compatible SDL3 is unavailable. The
first configure needs internet access. For an optimized build, use `windows-release` in
both CMake commands and CTest, and use `build\windows-release` in the launch commands.
The GUI needs an OpenGL 3.3-capable graphics driver.

## Evaluate the Windows ARM64 build

Install the MSVC ARM64 C++ tools alongside the same Windows SDK and CMake
tools. Use an ARM64 Native Tools command prompt on Windows on Arm. To
cross-build on an x64 PC, initialize the developer prompt with
`vcvarsall.bat x64_arm64`. Run the tests and launch the result on ARM64 Windows.
[Microsoft's ARM64 build instructions](https://learn.microsoft.com/en-us/cpp/build/cmake-presets-vs)

```powershell
cmake --preset windows-arm64-release
cmake --build --preset windows-arm64-release
ctest --preset windows-arm64-release
```

The ARM64 core build currently covers Mesen. The fetch checks its pinned source,
toolchain, and DLL hash. With 7-Zip on `PATH`, use a separate player profile
for the smoke test so an existing x64 installation can keep its own cores.

```powershell
python .\tools\fetch-cores.py --platform windows-arm64 --out build\arm64-smoke\cores
python .\tools\make-test-roms.py build\arm64-smoke\roms
.\build\windows-arm64-release\retroz.exe --headless --frames 120 --hash --verbose `
    --core build\arm64-smoke\cores\mesen_libretro.dll `
    --data-dir build\arm64-smoke build\arm64-smoke\roms\loop.nes
```

On an ARM64 test machine without OpenGL 3.3, run the windowed checks with the pinned
Mesa software driver. These environment variables apply to the current PowerShell session.
[ApiTrace Mesa build](https://github.com/apitrace/build-mesa/releases/tag/26.3.1-1)

```powershell
$driver = .\packaging\windows\software-gl.ps1 -Architecture arm64
$env:SDL_OPENGL_LIBRARY = Join-Path $driver 'opengl32.dll'
$env:GALLIUM_DRIVER = 'llvmpipe'
ctest --preset windows-arm64-release
.\build\windows-arm64-release\retroz.exe --frames 120 --hash `
    --core build\arm64-smoke\cores\mesen_libretro.dll `
    --data-dir build\arm64-smoke-windowed build\arm64-smoke\roms\loop.nes
```

The native build and core are available for evaluation. ARM64 runtime and
driver qualification are tracked in the [Windows backlog](backlog-windows.md#windows-arm64-evaluation).

## Install the default libretro cores

Tagged Windows ZIPs require you to install a 64-bit Windows libretro core separately.
Put its DLL in a `cores` directory beside the extracted `retroz.exe`, or in the folder
selected under **CONFIG → PATHS → CORES**. The library in the tagged ZIP uses still images.

Install 7-Zip and make its `7z.exe` available on `PATH`. From the repository root,
fetch the x64 cores pinned in `cores.lock.json` into the build folder. The fetch verifies
each archive and DLL before installing them. It builds Mesen from pinned source using
CMake, Ninja and a cached LLVM-MinGW download of about 180 MiB. The other cores come from
the Libretro Windows archive and the upstream melonDS DS 1.2.0 release. Use
`windows-release` in the paths below to install them for the Release executable.
[Libretro Windows 1.22.2 x86-64 archive](https://buildbot.libretro.com/stable/1.22.2/windows/x86_64/) ·
[melonDS DS 1.2.0 release](https://github.com/JesseTG/melonds-ds/releases/tag/v1.2.0)

```powershell
python .\tools\fetch-cores.py --platform windows-x86_64 `
    --out build\windows-debug\cores --licenses build\windows-debug\licenses\cores
```

| System | Default core |
| --- | --- |
| Super Nintendo | `snes9x` |
| NES / Famicom | `mesen` |
| Game Boy / Game Boy Color | `gambatte` |
| Game Boy Advance | `mgba` |
| Nintendo DS | `melondsds` |
| Nintendo 64 (Preview) | `mupen64plus_next` |
| PlayStation (Preview) | `swanstation` |
| Genesis / Mega Drive, Master System, Game Gear, Sega CD | `genesis_plus_gx` |
| Sega 32X | `picodrive` |

The per-user folder works for both Debug and Release. For a portable setup, put the DLLs
directly in a `cores` folder beside `retroz.exe`. **CONFIG → PATHS → CORES** takes priority,
followed by the per-user core folder and then the executable's `cores` folder. Close retroZ
before updating a loaded DLL. To try a single [Windows nightly](https://buildbot.libretro.com/nightly/windows/x86_64/latest/),
extract it to a separate directory and pass its DLL path to `--core`.

PlayStation and Sega CD need a BIOS dump matching the disc's region. Put it in
`%APPDATA%\retroZ\retroZ\system` or the BIOS directory selected in **CONFIG → PATHS**.
**CONFIG → BIOS** shows the expected filenames and checksums. Keep the track files next to
their `.cue` file. For other system-specific requirements and the separate Dolphin, Cemu, and
PPSSPP setups, see [Systems and cores](README.md#systems-and-cores) and the corresponding
sections in the main README.

For PSP games, use the x64 Visual Studio 2022 shell from the build instructions to
install PPSSPP and its matching assets.

```powershell
python .\tools\install-ppsspp.py --jobs 8
```

[PPSSPP setup, smoke test and removal](docs/ppsspp.md)

## GameCube and Wii with Dolphin

Build the pinned Windows x64 core and its matching Sys assets from the checkout.
Install Visual Studio 2026 Build Tools with **Desktop development with C++**,
MSVC 19.51.36252 or later, Windows SDK 10.0.22621 or later, and CMake 4.2 or
later. With a configured x64 developer shell, CMake 3.25 or later and Ninja,
you can also build with `--ninja`. Give each generator a separate `--build-dir`
if you switch between them.

```powershell
python .\tools\install-dolphin.py --jobs 8
python .\tools\install-dolphin.py --check
python .\packaging\windows\dolphin-smoke-test.py .\build\windows-release\retroz.exe `
    "$env:APPDATA\retroZ\retroZ\cores" --logs .\out\dolphin-smoke
```

The smoke test launches generated GameCube and Wii programs from an isolated
profile. On a Windows driver with Vulkan and Direct3D/OpenGL sharing, choose
**VULKAN** under **CONFIG → VIDEO → 3D → RENDERER**, then apply the setting to
reload the game. Windows defaults to OpenGL. To test Vulkan from the command
line, add `--renderer vulkan` to the smoke command.

To remove the optional core, close retroZ and run
`python .\tools\install-dolphin.py --uninstall`. For a separate install, include
the same `--install-to` path used during setup. Keep BIOS and saves in the player
data folder or in the folders selected under **CONFIG → PATHS**.

## Wii U with Cemu

Install the Windows x64 Cemu nightly into your user core folder. Use a graphics
driver with desktop OpenGL 4.1 or later.

```powershell
python .\tools\install-cemu.py
```

Open an unencrypted `.rpx` from **Load Game**, or use the
[Cemu homebrew smoke test](docs/packaging.md#cemu-wii-u). The installer records
the nightly's origin and SHA-256 in `cemu_libretro.json`.

To remove the core, close retroZ and move `cemu_libretro.dll` and
`cemu_libretro.json` out of `%APPDATA%\retroZ\retroZ\cores`. Use the directory
passed to `--install-to` if you chose a different one. Your Cemu settings and saves
live under `system\Cemu` and `saves\wiiu\Cemu` in the player data folder.

## Switch homebrew with Eden

From the checkout, install the pinned Windows x64 release of Eden.

```powershell
python .\tools\install-eden.py
```

Open the `.nro` file in retroZ. It launches Eden in a separate window and keeps
any loaded libretro game paused. Close Eden to return to retroZ. The default
executable is `%LOCALAPPDATA%\Programs\Eden\eden.exe`. For a separate install,
give `[paths] eden` the full path to its `eden.exe` in `retroz.cfg`.

To remove the optional install, close Eden and move its program folder out of
`%LOCALAPPDATA%\Programs`. Eden's standard data is under `%APPDATA%\eden`.
If you chose Eden's portable layout, keep the `user` folder from the installation.
[Windows smoke test and offline setup](docs/eden.md#windows-install-and-smoke-test)

## Play a game

Run `.\build\windows-debug\retroz.exe`, then drag a ROM onto the window or pick
**Add folder…** and double-click a game. You can also pass a ROM directly to the executable.

```powershell
.\build\windows-debug\retroz.exe 'C:\Games\NES\game.nes'
```

Use a Windows drive or UNC path for a ROM library on Linux. If the library is already
mounted inside WSL, use a path such as `\\wsl.localhost\Ubuntu\RetroPie\nes` in
**Add folder…**. The folder needs to be readable by the distribution's default user.
[WSL file access](https://learn.microsoft.com/en-us/windows/dev-environment/wsl-interop#access-linux-files-from-windows)

The default keyboard D-pad uses the arrow keys. Enter is Start and Right Shift is Select.
Press Esc to open the pause menu and Esc again to resume. With gamepad menu controls
enabled, hold Back (View on Xbox) and press the right shoulder button to open the pause
menu. Guide also works when Windows delivers it to retroZ. The east face button selects
**Resume**. Use **Classic menus → CONFIG → INPUT** to adjust keyboard or gamepad bindings.
On a Windows installation without Xbox Game Bar, a controller can bring up a Windows
message about an `ms-gamebar` link. Dismiss the message and return focus to retroZ.

The window stays responsive while retroZ checks a ROM, its disc files and nearby
automatic patches during an interactive launch.
Choose **Cancel** in the library or press Esc to stop opening it in either frontend.
Classic startup leaves its menus available after a cancelled open.
You can select another game once you cancel, even if the first check is still waiting for
its drive. The current game stays available to resume. If a game file or a track named by a
cue sheet or playlist is unavailable, the library shows its path. Reconnect a network
share or drive in File Explorer, or make a OneDrive file available offline. When Explorer
can reach the file, choose **Retry** in the library. If the OneDrive sync client is closed,
start OneDrive from the Start menu before retrying an online-only file.

The library can list Files On-Demand games while their contents are still online-only.
Choose **Download and play** to let OneDrive fetch the game. For offline play, right-click
the game in File Explorer and select **Always keep on this device** before disconnecting.

Windows writes retroZ-managed battery RAM in the background during play and pause.
A switch, close or quit waits for any pending battery save. **Cancel** in the library
or Esc in Classic menus keeps the current game open. If a write fails, the last
complete save remains on disk. Restore access to the save folder, then choose
**Retry** in the library or repeat the action in Classic menus.

During interactive Windows play, F2 writes the current state in the background. Wait
for the saved message before relying on the new state. A switch, close or quit waits
for a pending state write, and you can cancel the action while it waits. If the write
fails, restore access to the state folder and press F2 again. F4 pauses the game while
loading a state. Press Esc to cancel the load. F3 shows the slot picker while its
previews load and Esc closes it.

**Auto state save/load** and **Start at latest save** check the state folder in the
background when a game opens. Esc skips that check and starts play. A switch, close
or quit waits for any automatic state write as well. If the write fails, restore
access to the state folder and repeat the action.

The library keeps its cached games when a folder goes offline. Adding or removing a folder
and closing retroZ can continue while a library scan or thumbnail read waits for storage.
In the Classic **Load Game** window, you can type another path or press Esc to close the
window while a folder is being read. If the window says **FOLDER UNAVAILABLE**, press
Enter to retry after the folder is reachable.

retroZ follows the Windows default playback device. If Windows loses every playback
device, the game keeps running and sound returns when a device becomes available.
After sleep retroZ restarts audio and resets frame timing. If **Pause in background**
is enabled, bring the retroZ window back to the foreground to resume the game. If
retroZ switched from VSync to timer pacing, it tries VSync again when the window
returns.

## Verify with NES homebrew

Download the author's 2048 release and launch it in the window. Choose **New Game** with
Enter and use the arrow keys to move tiles. [2048 for NES, release 0.1](https://github.com/G42makes/nes_2048/releases/tag/0.1)

```powershell
New-Item -ItemType Directory -Force build\windows-smoke | Out-Null
$rom = Join-Path (Resolve-Path build\windows-smoke) '2048_v01.nes'
Invoke-WebRequest -UseBasicParsing `
    -Uri 'https://github.com/G42makes/nes_2048/releases/download/0.1/2048_v01.nes' `
    -OutFile $rom
.\build\windows-debug\retroz.exe --verbose $rom
```

For a bounded check, close that game window and run the command below. The log should identify
Mesen from the installed `mesen_libretro.dll`, report `frames: 120`, and print frame and audio
hashes. On the tested Windows x64 build, the title screen rendered and the process exited
with code 0 after 120 frames.

```powershell
.\build\windows-debug\retroz.exe --frames 120 --hash --verbose $rom
$LASTEXITCODE
```

For a smoke test using only repository-generated content, generate the loop ROMs and run the
SNES one through Snes9x. The test ROM loops without a playable screen, so use the logged core
name, frame count, and zero exit code to check the result.

```powershell
python .\tools\make-test-roms.py build\windows-smoke\loops
.\build\windows-debug\retroz.exe --headless --frames 120 --hash --verbose `
    .\build\windows-smoke\loops\loop.sfc
```

If retroZ cannot find a core, check that the ZIP was extracted and the x64 DLL is directly in
a core search folder. To diagnose selection, run with `--verbose` or force a core for one run
with `--core 'C:\path\to\mesen_libretro.dll'`. If the GUI cannot create an OpenGL context,
check the graphics driver in your desktop session. The active data folder contains `retroz.log`.

## Review a crash report

On Windows x64 and ARM64, retroZ can write a local text report for unhandled exceptions.
Open the `crashes` subfolder of the active data folder to review the version, exception
code and stack offsets before sharing the report. Include the applicable `retroz.log`
and ZIP checksum when reporting a problem.

To resolve the `retroz.exe` frames, extract the exact tested ZIP and place its separate
PDB next to the executable as `retroz.pdb`. With LLVM installed, pass the offsets shown
after `retroz.exe+` to `llvm-symbolizer` as relative addresses.

```powershell
$offset = Read-Host 'Offset from the crash report, including 0x'
llvm-symbolizer --relative-address --obj=retroz.exe $offset
```

## Build and verify the Windows ZIP

Use the same x64 developer shell and run the package script from the checkout root.
It puts the ZIP, its SHA-256 checksum and a separate `.pdb` file in `out\windows`.
The build checks the imports of every executable and DLL in the ZIP and stages the required
Visual C++ runtime DLLs. The import report is in
`build\windows-release\Testing\Temporary\WindowsImports.log`.
The smoke test unpacks it into a fresh directory and checks that games load the bundled cores.
Use `--windowed` on a desktop with OpenGL 3.3 and `--cross-drive` to test relocation through
a temporary drive-letter mapping. Pass `--previous-exe` with the path to an earlier installed
`retroz.exe` to check that the new executable recovers a battery save from a copy of its profile.
With `--windowed`, the test also saves and restores a savestate across relocation and upgrade.
With other retroZ sessions closed, add `--check-default-profile` to check that portable runs
leave the normal profile files unchanged.
The long ROM path check runs when Windows long paths are enabled.
[Microsoft's long path documentation](https://learn.microsoft.com/en-us/windows/win32/fileio/maximum-file-path-limitation)

```powershell
.\packaging\windows\package.ps1
python .\packaging\windows\smoke-test.py out\windows\retroZ-windows-x64.zip `
    --logs out\windows-smoke --windowed --cross-drive
```

Extract the ZIP and open **retroZ Launcher** from Explorer. Use `retroz.exe` for
command-line runs. Settings and saves go in
`%APPDATA%\retroZ\retroZ` by default. Create an empty `portable.txt` next to the
executable to keep them in the adjacent `data` folder instead. Use `--data-dir DIR`
to choose another profile or recover from an unwritable data folder. In the library,
**Settings → Data folder** shows the active location and opens it in Explorer.

To move a normal profile made by an older build, first run the new build in the
original profile and exit. Then copy the profile. This updates default save, state,
BIOS, core and screenshot paths to follow the profile. Custom paths keep their
configured locations.

To relocate a portable install, close retroZ and move the entire extracted folder.
Library, BIOS, save, state, shader and recent-game paths inside it follow the executable.
Paths configured outside the folder keep their full locations. If you used an earlier portable
build, start the new build in the original folder and exit once before moving it. This rewrites the
paths inside the install and copies the override for the selected shader to its portable name.

The base ZIP shows still images in the library. To include slang preset support, build
the pinned shader runtime in the x64 developer shell with Rust installed and add the
resulting DLL when packaging.

```powershell
.\tools\build-shader-runtime.ps1 -OutputDirectory build\windows-shader
.\packaging\windows\package.ps1 -ShaderRuntime build\windows-shader\librashader.dll
```

## Record a Windows gameplay compatibility run

Check the candidate ZIP's SHA-256 and extract it to a new directory. Record the Windows
edition and build, GPU and driver, display refresh and VRR setting, input device, game hash
and core revision from `cores.lock.json`. Start the game in a separate profile with verbose
logging. Use a windowed run and keep the game running at normal speed for two hours.

```powershell
$retroZProfile = Join-Path $env:TEMP ("retroZ-soak-" + [guid]::NewGuid())
.\retroz.exe --verbose --data-dir "$retroZProfile" "C:\games\2048.nes"
```

`retroz.log` in that profile records the renderer, audio driver and a line of **Present
timing** for each continuous minute of play. Mean and maximum frame intervals measure when
the frontend's OpenGL swaps finish. The missed interval count is an estimate at the current
pacing rate. The cumulative audio count measures SDL requests for more samples than retroZ
had queued. Use an audible or OS audio trace check if you also need to measure endpoint
glitches. Record the first and last minute lines and any interruptions.

Sample the game process's private memory and working set throughout the run. Use the PID of
the isolated instance if more than one copy of retroZ is running.

```powershell
$gamePid = 1234 # Replace with the PID from Task Manager's Details tab.
$clock = [Diagnostics.Stopwatch]::StartNew()
& {
    do {
        $process = Get-Process -Id $gamePid -ErrorAction Stop
        [pscustomobject]@{
            ElapsedSeconds = [math]::Round($clock.Elapsed.TotalSeconds, 3)
            PrivateBytes = $process.PrivateMemorySize64
            WorkingSetBytes = $process.WorkingSet64
        }
        $remaining = 7200 - $clock.Elapsed.TotalSeconds
        if ($remaining -gt 0) { Start-Sleep -Seconds ([math]::Min(15, $remaining)) }
    } while ($remaining -gt 0)
} | Export-Csv -Path (Join-Path $retroZProfile 'memory.csv') -NoTypeInformation
```
