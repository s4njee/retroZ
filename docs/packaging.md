# Packaging

## Linux AppImage

Linux releases use AppImage. Tagged releases contain the frontend and accept
player-installed cores. Development builds include the default cores. Choose
`retroZ-<version>-x86_64.AppImage` for Intel and AMD PCs or
`retroZ-<version>-aarch64.AppImage` for 64-bit ARM Linux. Make it executable and run it:

```bash
chmod +x retroZ-*-x86_64.AppImage
./retroZ-*-x86_64.AppImage
```

x86-64 CI tests Ubuntu 22.04, Debian 12, Fedora and Arch. The ARM64 build uses the
same Ubuntu 22.04 toolchain baseline and runs its smoke test on an ARM64 runner.
Raspberry Pi 5 and Asahi Linux hardware testing is tracked in the expansion backlog. The
AppImage runtime is static, so the host needs no `libfuse2`. Where FUSE is unavailable at all
(containers, some sandboxes), run it with `--appimage-extract-and-run` or set
`APPIMAGE_EXTRACT_AND_RUN=1`.

The AppImage uses the system's libcurl and OpenSSL 3 runtime. On Fedora releases
that ship OpenSSL 4, install `openssl3-libs` for the compatibility library. The
bundled bsnes and Flycast cores also need OpenMP (`libgomp1` on Ubuntu and Debian,
`libgomp` on Fedora).

The Nintendo DS core also needs the system's `libOpenGL.so.0`. Most desktops have it already. If
a DS game fails to load with that name in `retroz.log`, install `libopengl0` (Ubuntu, Debian) or
`libglvnd-opengl` (Fedora). It isn't bundled because it has to match the system's graphics driver
libraries.

### What is inside

| Path in the image | Contents |
| --- | --- |
| `usr/bin/retroz` | The app. SDL3 and libstdc++ are linked in statically; it needs glibc 2.35+ and the system network libraries listed above. SDL loads the X11, Wayland, ALSA, PulseAudio and PipeWire libraries at run time, and uses whichever the system has. |
| `usr/lib/retroz/cores/` | Development builds include the bundled cores (below). retroZ looks here when its executable is in a `bin/` directory. Cores in the user's `~/.local/share/retroZ/retroZ/cores` take priority, and `/usr/lib/libretro` and friends are searched after. |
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
- **Signing:** the local script and continuous build sign for local use. Tagged builds
  use Developer ID signing and notarization. The credentials are listed under
  [distribution channels](#distribution-channels).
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

The Windows ZIP carries the signed list and the licenses too. Its Mesen and melonDS DS cores come
from other builds than the buildbot's, so the list names the buildbot's copies of those two.

## Windows core updates

The Windows development package uses the default Libretro archive in
[`cores.lock.json`](../cores.lock.json) and any per-core `windows_archive` overrides.
An override records the upstream release tag, full source commit, ZIP hash, member
directory, DLL hash and the hash of the notices shipped with that binary. The
packager copies those notices from the verified ZIP. It builds Mesen from the pinned
source archive using the pinned x64 LLVM-MinGW toolchain. The installer checks the built
DLL against the lock and includes the Mesen and toolchain notices. Linux and macOS use
their own core entries and license files.

Use `python tools/fetch-cores.py --platform windows-x86_64 --print-hashes` to
inspect the selected DLL hashes after changing an archive or the Mesen build.
Rebuild from an x64 Windows host with CMake and Ninja, then run the extracted Windows
smoke test to verify the inventory and exercise the selected cores.

## Build the optional Windows installer

Build the installer from the final tagged Windows x64 ZIP and its adjacent
`.sha256` file. Use Inno Setup with the command-line compiler `ISCC.exe`. The
installer was built with Inno Setup 6.7.4. Pass `-Compiler` if `ISCC.exe` is
outside `PATH`. [Inno Setup downloads](https://jrsoftware.org/inno-setup/downloads)

```powershell
.\packaging\windows\build-installer.ps1 `
    -Archive .\out\windows\retroZ-0.1.0-rc.1-windows-x64.zip
```

The command verifies the ZIP checksum and executable version, then writes the
setup executable and its SHA-256 checksum. Setup keeps the ZIP's application
files and uses `%LOCALAPPDATA%\Programs\retroZ` by default. Its optional
**Open with** task registers a per-user handler for common cartridge extensions.
[Windows Open with registration](https://learn.microsoft.com/en-us/windows/win32/shell/how-to-include-an-application-on-the-open-with-dialog-box)

Qualify setup from a standard account. Verify the Start menu shortcut, a
cartridge opened from **Open with** after opting in, and an in-place upgrade
with an existing profile and an existing default app. Uninstall from **Installed
apps** and check the profile and other file handlers. Keep the tagged ZIP in the
release for players who prefer extracting it or using portable mode. The local
installer build does not publish release assets.

## CI and releases

`.github/workflows/package.yml`:

1. **Linux AppImage**: builds and tests as above, and uploads the AppImage and its `.sha256`
   as `appimage-<attempt>`.
2. **Run on …**: runs the smoke test on Ubuntu 24.04, Debian 12, Fedora and Arch containers
   with Xvfb and Mesa.
3. **macOS app**: builds and tests as above on an Apple Silicon runner, and uploads the `.zip` and
   its `.sha256` as `macos-app-<attempt>`.
4. **Windows x64 ZIP** builds the package, with symbols, CTest logs, its JUnit report and
   available screenshots in separate artifacts. Stable tags use a dedicated signing job before
   uploading the final ZIP and checksum as `windows-x64-<attempt>`. Other builds upload it
   directly from the build job.
   The Windows smoke job downloads the ZIP, verifies its digest and runs from an extracted
   folder with isolated player data. Both jobs use a [pinned Mesa llvmpipe driver](https://github.com/pal1000/mesa-dist-win/releases/tag/26.2.8)
   for windowed OpenGL and shader checks on the runner. The driver stays outside the
   archive. The tagged ZIP omits libretro cores and the video runtime. Its smoke job
   verifies the contents before testing with pinned cores installed into isolated player data.
   The summary groups passed, skipped, unavailable and failed checks.
   `candidate.log` records the archive, digest, app version and run outcome. The same
   `windows-x64-smoke-logs-<attempt>` artifact includes `package-artifact.txt`, which
   names the exact ZIP artifact downloaded by that smoke job.
5. **Generate tagged distribution manifests** (stable tags only) writes the package-channel files
   from the finished downloads, including the signed Windows ZIP.
6. **Publish** (pushes only, once all of these pass):
   - on `main`, replaces the files of the `continuous` prerelease, so the latest development
     build is always at
     `https://github.com/s4njee/retroZ/releases/download/continuous/retroZ-continuous-x86_64.AppImage`
     and `retroZ-continuous-macos-arm64.zip` beside it. If `RETROZ_PUBLISH_WINDOWS` is `true`,
     the publishing job matches the ZIP to its completed smoke receipt, uploads the ZIP and
     checksum, then verifies the downloaded release assets. A retry of an older commit skips
     the upload when `main` has moved on.
   - on a `vX.Y.Z` or `vX.Y.Z-rc.N` tag, creates the release with generated notes and the Linux
     and macOS assets. A retry accepts an existing published release with the expected
     Linux and macOS files. The Windows ZIP stays in the tagged Package run for qualification.

Pull requests build and test all three platforms and upload the artifacts for inspection.
Artifact names end in the attempt that produced them, so a rerun keeps the previous
artifacts available. A job that reruns on its own consumes artifact names from the jobs
that produced its inputs. [GitHub documentation on rerunning jobs](https://docs.github.com/en/actions/how-tos/manage-workflow-runs/re-run-workflows-and-jobs)

To test portable relocation on a second Windows volume, pass `--windowed --relocate-to E:\`
to [the Windows smoke test](../packaging/windows/smoke-test.py). It moves the test install
into a temporary folder under that path and removes the folder after verification.

To reproduce the software OpenGL run on a Windows desktop, build the ZIP with
`-ShaderRuntime`, then load the pinned driver for the smoke test.

```powershell
$driver = .\packaging\windows\software-gl.ps1
python .\packaging\windows\smoke-test.py out\windows\retroZ-windows-x64.zip `
    --software-gl $driver --logs out\windows-smoke
```

### Qualify and publish a tagged Windows candidate

To build a tagged Windows candidate locally, pass the tag to the packager.

```powershell
.\packaging\windows\package.ps1 -ReleaseTag v0.1.0-rc.1
```

The tag's numeric version must match the CMake project version. The ZIP name, About
box, `--version`, and both executables' Windows version properties carry the full
version, including any release candidate suffix. Pass the built `librashader.dll` with
`-ShaderRuntime` for release qualification. The ZIP contains still-image library support.
To reproduce the tagged smoke run, install the pinned test cores outside the ZIP.

```powershell
$testBundle = 'out/windows-test-cores'
python tools/fetch-cores.py --platform windows-x86_64 `
    --out "$testBundle/cores" --licenses "$testBundle/licenses/cores"
python packaging/windows/smoke-test.py out/windows/retroZ-0.1.0-rc.1-windows-x64.zip `
    --test-core-bundle $testBundle --windowed --check-default-profile --logs out/windows-smoke
```

The smoke receipt verifies the checksum, core-free package layout, core installation
diagnostic, version, generated games, windowed OpenGL, bundled shader, shader fallback,
library stills, portable relocation and default-profile comparison.
The offline qualification runs cover the physical hardware and controls for that ZIP.

For stable tags, configure the GitHub Actions `windows-release` environment for protected
release tags and apply the repository's release approval rules. Add `WINDOWS_SIGNING_PFX`
as the base64-encoded trusted Windows code-signing PFX and `WINDOWS_SIGNING_PASSWORD`
as its password in that environment. The signing job applies timestamped Authenticode
signatures to `retroz.exe` and `retroZ Launcher.exe` before packing the final ZIP. The
smoke test checks both extracted signatures, and promotion requires that check to pass on
the exact ZIP. Use the `windows-x64-<attempt>` artifact named in the passing smoke job's
summary for qualification. [GitHub environment protection](https://docs.github.com/en/actions/how-tos/deploy/configure-and-manage-deployments/manage-environments) · [Microsoft SignTool](https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool)

To rebuild a stable candidate for an existing tag, dispatch **Package** with
`gh workflow run package.yml --ref v0.1.0`, substituting the release tag.
The run uses the same signing environment and tests the signed ZIP. Use the new
Package run ID and ZIP checksum when qualifying the rebuilt candidate.
[GitHub CLI workflow dispatch](https://cli.github.com/manual/gh_workflow_run)

1. Copy the ZIP and checksum from the successful tagged Package run to a clean Windows
   10 x64 system and a clean Windows 11 x64 system. Copy [the qualification script](../packaging/windows/qualify.ps1)
   and the same local 2048 ROM to both machines. Supply the separate x64 Mesen DLL from the
   pinned test core bundle. Match its SHA-256 to the `Mesen SHA-256` line in `candidate.log`.
   Note the Package run ID and full build commit.
2. Sign in as a standard user and disconnect the network. In Windows PowerShell, run the
   script with the candidate details, active display refresh rate and your Xbox controller model.
   Use a distinct output file for each machine. The script verifies the ZIP, extracts it,
   runs the command-line game and prompts for the Explorer, keyboard, controller and save checks.
   Follow the [Windows release checklist](../backlog-windows.md#record-for-each-release-candidate).

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\qualify.ps1 `
       -Archive .\retroZ-0.1.0-rc.1-windows-x64.zip -Game .\2048.nes `
       -MesenCore .\mesen_libretro.dll `
       -PackageRun $packageRun -SourceCommit $packageCommit -RefreshHz 60 `
       -Controller 'USB Xbox Wireless Controller' -OutputFile .\windows-10.json
   ```

   Use the script copied from a trusted checkout. The execution policy applies to this
   PowerShell session. [Microsoft PowerShell command-line reference](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_powershell_exe?view=powershell-5.1)

   For the upgrade check, copy data made by the previous Windows release into a test folder
   and launch the candidate with `--data-dir` pointing there. Verify that it can reopen the save.
   If no previous Windows release is available, record that reason in the script.
3. Combine the records in a JSON array. Once the bundle is cleared to distribute, set the
   repository variable `RETROZ_PUBLISH_WINDOWS` to `true`. Run **Publish qualified Windows ZIP**
   from the default branch with the tag, Package run ID, verified ZIP digest and JSON array.

   ```powershell
   $records = @('windows-10.json', 'windows-11.json') | ForEach-Object {
       Get-Content -LiteralPath $_ -Raw | ConvertFrom-Json
   }
   ConvertTo-Json -InputObject @($records) -Depth 6 -Compress
   ```

   The workflow checks the required results for both machines against the tag, build commit,
   Package run, ZIP digest and Mesen DLL digest from the latest execution of the smoke job.
   It downloads the ZIP named by that execution, which may come from an earlier attempt.
   If a rerun changes the ZIP digest, qualify those new bytes before promotion. It uploads
   the verified ZIP and checksum, then downloads them again for verification. It retains the offline
   records as a qualification artifact. Keep the `windows-x64-symbols-<attempt>` artifact
   named in the smoke job summary with the test record for crash diagnosis.

If a Windows asset already exists, the workflow checks its bytes and can finish an interrupted
upload of its companion file. A different asset requires review before it can be replaced.
The release policy fixture runs without GitHub credentials on a machine with Bash and jq.

```bash
python3 tests/windows_publish_release.py
```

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

To build the unencrypted smoke fixture, use a shell with the devkitPro Wii U
toolchain on Linux or WSL. Run these commands from the checkout.
[Wii U toolchain and SDK](https://github.com/devkitPro/wut)

```bash
export DEVKITPRO=/opt/devkitpro
mkdir -p out/wiiu-fixture
"$DEVKITPRO/devkitPPC/bin/powerpc-eabi-gcc" -DESPRESSO -mcpu=750 -meabi -mhard-float -O2 \
    -ffunction-sections -fdata-sections -I"$DEVKITPRO/wut/include" \
    -specs="$DEVKITPRO/wut/share/wut.specs" tests/data/wiiu-frame-probe.c \
    -L"$DEVKITPRO/wut/lib" -lwut -o out/wiiu-fixture/frame-probe.elf
"$DEVKITPRO/tools/bin/elf2rpl" out/wiiu-fixture/frame-probe.elf out/wiiu-fixture/frame-probe.rpx
```

On a Windows desktop, install Cemu into an isolated profile and run the
fixture with a Windows build. Verify the TV output alternates between green
and red, resize the window, then check that the alternating output returns.

```powershell
python .\tools\install-cemu.py --install-to .\out\wiiu-fixture\profile\cores
.\build\windows-release\retroz.exe --verbose --data-dir .\out\wiiu-fixture\profile `
    --frames 360 --hash .\out\wiiu-fixture\frame-probe.rpx
```

For the resize check, omit `--frames 360 --hash` and close retroZ after checking
both colors.

After closing retroZ, move the Cemu DLL and receipt out of that profile's
`cores` folder and rerun the same command. The missing-core message should give
the install command. Restore the two files and check that the same profile
still loads the fixture. Check that `system\Cemu` and `saves\wiiu\Cemu` survived
removal.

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
  - **On Windows:** the job uses x64 MSVC and Ninja. It runs
    `packaging/windows/dolphin-smoke-test.py` with Mesa llvmpipe and uploads the two
    boot logs. The smoke test opens GameCube and Wii homebrew for 300 frames each
    and checks the compiled revision and mirrored Sys assets.
    [Windows setup and local smoke commands](../README-WINDOWS.md#gamecube-and-wii-with-dolphin)
  - **On macOS:** the checkout installer has been verified locally on Apple Silicon with
    GameCube and Wii homebrew using OpenGL. Repeat the test in a desktop session with
    `python3 packaging/macos/dolphin-smoke-test.py ~/Applications/retroZ.app CORE_DIR`,
    where `CORE_DIR` is the directory printed by the checkout installer.
    On macOS the installer uses bundled curl's `pipe()` fallback because the macOS 27 SDK
    exposes `pipe2()` even when building for older macOS versions.
  - The Windows and macOS CI jobs are experimental until their first hosted runs pass.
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

Players who don't want to compile it can run `tools/install-dolphin-nightly.py`, which downloads
libretro's latest nightly core and the `Data/Sys` of the commit it was built from. Nothing about
that build is pinned, so packages don't use it.

The core needs only libudev besides the C and C++ runtimes. Its other libraries are Dolphin's
bundled copies (`cores/dolphin/options.cmake`).


## Distribution channels

A push of a stable `vMAJOR.MINOR.PATCH` tag runs the release workflow. Match the
version in `CMakeLists.txt` before tagging. The workflow builds core-free Linux
AppImages for x86-64 and ARM64, a Developer ID signed and notarized Apple Silicon
app, and an Authenticode-signed Windows x64 portable ZIP. It archives the tagged
source and checks the published SHA-256 values against the bytes before generating
the four submissions. It signs the release checksum list with the release OpenPGP
key. The generated files are in `retroZ-VERSION-distribution.tar.gz` and the
`tagged-distribution` workflow artifact.

| Channel | Generated files | Maintainer and submission |
| --- | --- | --- |
| Flathub | `flathub/io.github.s4njee.retroz.yml` and versioned AppStream metadata. The X8 build recipe uses the source archive and its checksum. | The retroZ release maintainer submits the initial application and verifies the GitHub account in Flathub. Subsequent manifests go through the Flathub application repository. [Submission](https://docs.flathub.org/docs/for-app-authors/submission) · [Maintenance](https://docs.flathub.org/docs/for-app-authors/updates/) |
| AUR | `aur/PKGBUILD` and `aur/.SRCINFO`. Builds retroZ from the tagged source archive with system SDL3. | The registered AUR package maintainer commits both files to the `retroz` AUR repository. Set `AUR_MAINTAINER` to the maintainer's contact line before submitting. [AUR submission guidelines](https://wiki.archlinux.org/title/AUR_submission_guidelines) |
| Homebrew | `homebrew/Casks/r/retroz.rb`. Installs the Apple Silicon app from the signed ZIP. | The retroZ release maintainer audits the cask and submits the version and checksum update to the Homebrew tap that accepts the package. [Cask contribution guide](https://github.com/Homebrew/homebrew-cask/blob/main/CONTRIBUTING.md) |
| winget | `winget/manifests/s/s4njee/retroZ/VERSION/`. Installs the Windows portable ZIP and creates the `retroz` command alias. | The retroZ release maintainer runs `winget validate --manifest <directory>`, checks installation on Windows, and submits the manifests to `microsoft/winget-pkgs`. [Microsoft submission guide](https://learn.microsoft.com/en-us/windows/package-manager/package/repository) |

Each registry's maintainer account and first submission need to be set up. The
release workflow produces submission-ready files. Registry review and publication
happen in those repositories.

The signing steps use these GitHub Actions settings.

| Platform | Repository secrets | Repository variables |
| --- | --- | --- |
| macOS | `MACOS_SIGNING_P12` (base64 Developer ID Application certificate), `MACOS_SIGNING_PASSWORD`, `APPLE_NOTARY_KEY` (base64 App Store Connect key) | `MACOS_SIGNING_IDENTITY`, `APPLE_NOTARY_KEY_ID`, `APPLE_NOTARY_ISSUER` |
| Windows | `WINDOWS_SIGNING_PFX` (base64 code-signing PFX), `WINDOWS_SIGNING_PASSWORD` | |
| Release checksum list | `RELEASE_GPG_KEY` (base64 private key export), `RELEASE_GPG_PASSPHRASE` | `RELEASE_GPG_FINGERPRINT` |

The workflow verifies Mac notarization and the Windows signature before publication.
The release owner publishes the OpenPGP fingerprint through a trusted channel so
players can verify `SHA256SUMS.asc`. The `continuous` prerelease follows its existing
development packaging workflow.

### Core distribution decision

These registry submissions and tagged assets omit core binaries. retroZ's distributed
frontend contains GPL-2.0-only ZSNES-derived code and data. Some optional cores have
GPLv3 or additional redistribution terms. Dynamic loading by itself does not resolve
whether a particular distribution combines the works. Bundling those cores remains
a separate release decision that requires a licensing review. Players can supply
compatible cores through the configured **CORES** directory. [GNU GPL FAQ on plug-ins](https://www.gnu.org/licenses/gpl-faq.html#GPLPlugins) · [GNU GPL FAQ on GPL version compatibility](https://www.gnu.org/licenses/gpl-faq.html#v2v3Compatibility)

The three main package entry points audit their staged payload before archiving it. The
audit rejects game images, BIOS directories, archives and unexpected shared libraries. The
Flatpak workflow also checks both payloads for games and BIOS files. Generated smoke-test
ROMs live outside the installed payload.

`SOURCES.md` beside the platform's license files records the retroZ and SDL3 revisions. It
points to the bundled licenses and source notices for optional runtimes, and to the
commit-pinned source archives for cores built on ARM64 Linux. The stable buildbot archives
and Apple Silicon nightlies still need upstream binary-to-source revision records if they
are to be bundled in a tagged release. Buildbot hashes verify the binaries as downloaded.

Tagged packages use the library's still-image mode. A local package with `retroz-video`
includes the FFmpeg source and license notice and the `FFmpeg-build.sh` build recipe.
The [library plan](library-plan.md#8-open-questions) records the codec policy.
