# Packaging

## Linux AppImage

The Linux release is an AppImage containing retroZ and its default cores. Choose
`retroZ-<version>-x86_64.AppImage` for Intel and AMD PCs or
`retroZ-<version>-aarch64.AppImage` for 64-bit ARM Linux. Make it executable and run it:

```bash
chmod +x retroZ-*-x86_64.AppImage
./retroZ-*-x86_64.AppImage path/to/game.sfc
```

x86-64 CI tests Ubuntu 22.04, Debian 12, Fedora and Arch. The ARM64 build uses the
same Ubuntu 22.04 toolchain baseline and runs its smoke test on an ARM64 runner.
Raspberry Pi 5 and Asahi Linux hardware testing is tracked in the expansion backlog. The
AppImage runtime is static, so the host needs no `libfuse2`. Where FUSE is unavailable at all
(containers, some sandboxes), run it with `--appimage-extract-and-run` or set
`APPIMAGE_EXTRACT_AND_RUN=1`.

The Nintendo DS core also needs the system's `libOpenGL.so.0`. Most desktops have it already. If
a DS game fails to load with that name in `retroz.log`, install `libopengl0` (Ubuntu, Debian) or
`libglvnd-opengl` (Fedora). It isn't bundled because it has to match the system's graphics driver
libraries.

### What is inside

| Path in the image | Contents |
| --- | --- |
| `usr/bin/retroz` | The app. SDL3 and libstdc++ are linked in statically; it needs only glibc 2.35+. SDL loads the X11, Wayland, ALSA, PulseAudio and PipeWire libraries at run time, and uses whichever the system has. |
| `usr/lib/retroz/cores/` | The bundled cores (below). retroZ looks here when its executable is in a `bin/` directory. Cores in the user's `~/.local/share/retroZ/retroZ/cores` take priority, and `/usr/lib/libretro` and friends are searched after. |
| `usr/share/licenses/retroz/` | retroZ's license, the ZSNES provenance note, SDL3, miniz, libchdr (with its decoders) and snes_ntsc licenses, and each core's license with a link to its source. |
| `retroz.desktop`, `retroz.png` | Desktop entry (with MIME types for ROM files) and icon, for AppImage desktop integration tools. |

Settings, saves and states go to `~/.local/share/retroZ/` as usual; the image itself is
read-only.

### Bundled cores

`cores.lock.json` pins the cores: one archive from a fixed libretro buildbot stable release
(currently 1.22.2), with the SHA-256 of the archive, of each core inside it and of each core's
license file. `tools/fetch-cores.py` downloads the archive, checks every hash and writes only
verified files:

```bash
python3 tools/fetch-cores.py --out build/cores --licenses build/core-licenses
```

| System | Core | License |
| --- | --- | --- |
| SNES | snes9x | Snes9x license (non-commercial) |
| NES | mesen | GPL-3.0 |
| Game Boy / Color | gambatte | GPL-2.0 |
| Game Boy Advance | mgba | MPL-2.0 |
| PlayStation | swanstation | GPL-3.0 |
| Nintendo 64 | mupen64plus_next | GPL-2.0 |
| Nintendo DS | melondsds | GPL-3.0 |
| Genesis / Mega Drive, Master System, Game Gear, Sega CD | genesis_plus_gx | Genesis Plus GX license (non-commercial) |
| 32X | picodrive | PicoDrive license (non-commercial) |
| Saturn | mednafen_saturn, kronos where available | GPL-2.0 |
| Dreamcast | flycast | GPL-2.0 |
| PC Engine / TurboGrafx-16, SuperGrafx, PC Engine CD | mednafen_pce | GPL-2.0 |
| Neo Geo Pocket and Color | mednafen_ngp | GPL-2.0 |
| WonderSwan and Color | mednafen_wswan | GPL-2.0 |
| Virtual Boy | mednafen_vb | GPL-2.0 |
| Atari 2600 | stella | GPL-2.0 |
| Atari 7800 | prosystem | GPL-2.0 |
| Atari Lynx | handy | Zlib |
| Super Game Boy | bsnes | GPL-3.0-or-later |
| Arcade | fbneo | FinalBurn Neo license (non-commercial) |

To move to a newer release, change the archive `url`, `sha256` and `size` in the lock file,
run `tools/fetch-cores.py --print-hashes` to get the new core hashes, and update them.

The buildbot stable release lacks a Linux ARM64 archive. On ARM64, the same tool builds all
cores from source using the `linux_arm64_source` hashes in the lock file. The hashes also
pin PicoDrive submodules and melonDS DS's CMake dependencies. The ARM64 AppImage ships
these cores in the package and has no signed online core catalog.

Beetle Saturn is bundled on Linux, Windows and Apple Silicon. Kronos is bundled on
Linux and Windows, and can be selected with `--core kronos`. [Saturn performance](perf.md)

Saturn uses **GAME → DISC** for `.m3u` playlists. Place `sega_101.bin` (Japan) or
`mpr-17933.bin` (USA and Europe) in the BIOS folder. Kronos also accepts
`kronos/saturn_bios.bin`. Select **3D Control Pad** in **CONFIG → INPUT** where the core
offers it. Saturn stores internal backup RAM as `.bkr` or `.srm`, depending on the core's
save format, and the backup cartridge as `.bcr` in the Saturn save folder.

Dreamcast opens `.gdi`, `.cdi` and `.chd` with Flycast's OpenGL renderer. Its built-in
BIOS boots homebrew and games, and `dc/dc_boot.bin` and `dc/dc_flash.bin` are optional
in the BIOS folder. VMUs default to per-game files and Flycast handles their on-screen
display in **CORE OPTS**.

The packages include FinalBurn Neo's non-commercial license and a driver-name index
generated from the arcade DAT at the pinned source revision. The index lets retroZ
recognize arcade ZIPs by filename when their contents do not identify a console game.
Keep each ZIP intact and use its FBNeo set name. Put any required parent set beside the
game, and put BIOS archives such as `neogeo.zip` beside it or in `fbneo/` in the BIOS
folder. retroZ reports missing archives by name.

### Building it

CI builds the AppImage in a clean `ubuntu:22.04` container with
`packaging/linux/build-in-container.sh`. The same command works locally with Docker:

```bash
docker run --init --rm -v "$PWD:/src:ro" -v "$PWD/build/appimage:/out" -e HOST_UID=$(id -u) ubuntu:22.04 /src/packaging/linux/build-in-container.sh /out
```

The script installs the build dependencies (GCC 13 from the Ubuntu toolchain PPA, CMake from
PyPI), configures the `linux-package` preset (Release, SDL3 built from source and linked
statically, static libstdc++), runs the test suite under Xvfb, fetches the cores, assembles the
image with `packaging/linux/build-appimage.sh` (mksquashfs plus the pinned
`AppImage/type2-runtime` release, checked by SHA-256) and finally runs
`packaging/linux/smoke-test.sh` on the result.

The smoke test makes original ROMs with `tools/make-test-roms.py`, runs them for 120 frames,
and checks that the cores loaded from inside the image. With a display it also opens the GUI.

## Flatpak

The Flatpak workflow builds `retroZ-x86_64.flatpak` and `retroZ-cores-x86_64.flatpak` on
the Freedesktop 25.08 runtime. It tests a ROM through the core extension and starts the
GUI in Game Mode. Install both bundles with Flatpak 1.16 or later:

```bash
flatpak install --user ./retroZ-x86_64.flatpak
flatpak install --user ./retroZ-cores-x86_64.flatpak
flatpak run io.github.s4njee.retroz
```

The app reads games in your home directory and stores its data under
`~/.var/app/io.github.s4njee.retroz/data/retroZ/`. To browse a removable drive, grant the
app read access to that drive's ROM folder in your Flatpak settings.

See [Steam Deck setup](../packaging/steam-deck/README.md) for the non-Steam shortcut,
controller layout and artwork.

## macOS app

The macOS release is `retroZ-<version>-macos-arm64.zip`, which holds `retroZ.app` for Apple Silicon
Macs. One command builds, tests and packs it, in CI and on your own Mac:

```bash
packaging/macos/package.sh build/macos-package
```

It builds the `macos-release` preset with SDL3 linked statically and runs the test suite, then gets
the cores and tries cheats on them. It builds the shader runtime with Rust
(`SKIP_SHADER_RUNTIME=1` leaves that out), puts the app together with
`packaging/macos/build-app.sh`, packs it, unpacks it again and runs
`packaging/macos/smoke-test.sh` on what came out.

| Path in the app | Contents |
| --- | --- |
| `Contents/MacOS/retroz` | The program |
| `Contents/PlugIns/cores/` | The bundled cores. Cores in the player's data folder take priority. |
| `Contents/Frameworks/` | The shader runtime |
| `Contents/Resources/core-licenses/` | Each core's license, and `CORES.md` with the date and SHA-256 of each core |

- **The cores aren't pinned.** libretro's stable releases have no Apple Silicon cores, only the
  latest nightly build at a fixed address. `cores.lock.json` names that address, and two apps built
  on different days can have different cores.
- **The app isn't notarized.** It is signed for local use, so macOS asks the player to allow it in
  System Settings. Notarizing needs a paid Apple Developer account
  ([plan](../plan.md), E8.3).
- **Dolphin, PPSSPP and Cemu** aren't in it. Their installers put them in the player's data folder.

## Signed core downloads

Packaging uses OpenSSL to sign `core-catalog.ini` with a temporary release key and
embeds the public key into the executable. The catalog contains each core's version,
source archive, archive and library SHA-256 hashes, and the SHA-256 of its accompanying
license. The private key stays in a temporary build directory. Linux uses the
system libcurl and libcrypto, macOS uses NSURLSession and Security, and Windows uses
WinHTTP and Windows cryptography. The release packages do not include a TLS library.

Linux x86-64 and Windows x86-64 use the fixed libretro 1.22.2 stable archives. The
buildbot currently publishes Apple Silicon cores only under `latest`. The Apple
Silicon package accepts a download only while its archive matches the signed list.
When the nightly changes, use a newer retroZ build with the new signed list.

Linux and macOS build their full packages by default. Set `SKIP_BUNDLED_CORES=1` for a
small package that still includes all the catalog and license files.

### Windows x86-64 ZIP

From an x64 MSVC developer shell with PowerShell 7, CMake, Ninja, Python, 7-Zip and
OpenSSL on PATH, run `pwsh -File packaging/windows/package.ps1 out`. Add `-Small`
for a download-only package. The full package includes the fixed Windows cores.
The macOS package's hardened runtime uses `disable-library-validation` so it can
load verified downloaded cores and cores installed by the player.

## CI and releases

`.github/workflows/package.yml`:

1. **Linux AppImage**: builds and tests as above, and uploads the AppImage and its `.sha256`
   as the `appimage` artifact.
2. **Run on …**: runs the smoke test on Ubuntu 24.04, Debian 12, Fedora and Arch containers
   with Xvfb and Mesa.
3. **macOS app**: builds and tests as above on an Apple Silicon runner, and uploads the `.zip` and
   its `.sha256` as the `macos-app` artifact.
4. **Publish** (pushes only, once all of these pass):
   - on `main`, replaces the files of the `continuous` prerelease, so the latest development
     build is always at
     `https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-x86_64.AppImage`
     and `retroZ-continuous-macos-arm64.zip` beside it;
   - on a `vX.Y.Z` tag, creates the release `retroZ X.Y.Z` with generated notes.

Pull requests run steps 1 to 3 only.

## Videos (`retroz-video`)

The library's videos are played by `retroz-video`, a library of its own that retroZ opens when it
starts. It holds the parts of FFmpeg that read MP4 files with H.264 video and AAC or MP3 sound.
Without it, retroZ shows pictures, so a package can leave it out. Its source and license are in
[`third_party/ffmpeg/`](../third_party/ffmpeg/README.md).

```bash
tools/build-video-runtime.sh build/retroz-video/lib
```

The script downloads FFmpeg once, checks it, and builds again only when something changed. It needs
a C compiler, `make`, `curl` and, on x86 processors, `nasm`; on Windows, run it in an MSYS2 MinGW
shell. Where the result goes:

| Package | How it gets in |
|---|---|
| `./build.sh` | Builds it and puts it in the app |
| `packaging/macos/build-app.sh` | Set `RETROZ_VIDEO_RUNTIME` to the file |
| `packaging/linux/build-appimage.sh` | Set `RETROZ_VIDEO_RUNTIME` to the file |
| `packaging/linux/build-in-container.sh` | `WITH_VIDEO_RUNTIME=1` builds, tests and adds it |
| Anything else | Put it beside retroZ's program |

`RETROZ_VIDEO_LIBRARY=FILE retroz_tests -tc='retroz-video*'` tries a build of it with the clips in
`tests/data/video/`. H.264 has patents that FFmpeg's license doesn't cover: whether retroZ's
downloads may include it has to be settled before a release ([plan](library-plan.md), section 8).

## Cemu (Wii U)

Cemu's core isn't bundled. libretro only has nightly builds of it, at an address whose contents
change, so `cores.lock.json` can't pin one. `tools/install-cemu.py` fetches the latest build and
writes its SHA-256 and date to `cemu_libretro.json` beside it. On macOS it needs MoltenVK and
libusb, from the app's `Frameworks` folder or from Homebrew.

## Dolphin (GameCube and Wii)

Dolphin's libretro core isn't bundled in any package yet: that waits for its licenses to be
collected ([plan](dolphin-plan.md), E12.9). It's built from source with
`tools/install-dolphin.py`, the same script a player with a checkout runs, and checked in two
places:

- **CI:** the `Dolphin core` jobs in `.github/workflows/ci.yml` build it on Linux, Windows and
  macOS.
  - **Caching:** the build is cached by everything that decides it: `dolphin.lock.json`,
    `options.cmake`, `externals.txt` and the script. A cache hit skips the build.
  - **On Linux:** the job also builds retroZ and runs `packaging/linux/dolphin-smoke-test.sh`
    under Xvfb. That runs a GameCube test program for 300 frames with the core's OpenGL
    renderer.
  - **Windows and macOS CI:** the jobs are still experimental. The checkout installer has
    been verified locally on Apple Silicon with GameCube and Wii homebrew using OpenGL.
    Repeat the test in a desktop session with
    `python3 packaging/macos/dolphin-smoke-test.py ~/Applications/retroZ.app CORE_DIR`,
    where `CORE_DIR` is the directory printed by the checkout installer.
    On macOS the installer uses bundled curl's `pipe()` fallback because the macOS 27 SDK
    exposes `pipe2()` even when building for older macOS versions.
- **The packaging container:** `build-in-container.sh` with `WITH_DOLPHIN=1` also builds the
  core with the container's GCC 13, lists the libraries it needs and runs the smoke test.
  - **Fetch first:** the container mounts the source read-only, so fetch Dolphin on the host
    first.
  - **Shared memory:** Dolphin keeps the emulated RAM in shared memory, so the container needs
    more than Docker's 64 MB default.

```bash
python3 tools/install-dolphin.py --fetch-only
docker run --init --rm --shm-size=1g -v "$PWD:/src:ro" -v "$PWD/build/appimage:/out" -e HOST_UID=$(id -u) -e WITH_DOLPHIN=1 ubuntu:22.04 /src/packaging/linux/build-in-container.sh /out
```

The core needs only libudev besides the C and C++ runtimes. Its other libraries are Dolphin's
bundled copies (`cores/dolphin/options.cmake`).
