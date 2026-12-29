# Plan: GameCube and Wii with Dolphin

This plan adds GameCube and Wii to retroZ through Dolphin. Dolphin's source lives in the repo
as a git submodule and can be moved to any Dolphin release tag with one command (section 4).

**Installing it is a script.** Someone with a retroZ checkout runs
`python3 tools/install-dolphin.py`. It:

- fetches the pinned Dolphin source
- builds the libretro core
- installs the core and Dolphin's data where retroZ finds them

Release packages get their core from the same script (decision 4).

It is milestone **M12** in `plan.md`'s numbering. It follows the rest of the plan's
conventions (§4 there): IDs, personas, the Definition of Done and S/M/L sizes.

---

## 1. Where things stand

Researched on 2026-12-03.

### Dolphin

- **Upstream:** `github.com/dolphin-emu/dolphin`, GPL-2.0-or-later.
  - **Releases:** tagged `YYMM`, with hotfix tags after them: 2503, 2503a, 2506, 2506a, 2509,
    2512, 2603, 2603a, 2606, 2606a, 2609, 2609a, 2609b. Dev builds aren't tagged. The tags are
    annotated tag objects. (There are a few ancient tags, such as `nJoy`, that no plan should
    ever target.)
  - **Build:** CMake 3.25 or later, C++23.
  - **Size:** the repository is about 565 MB. It has 34 submodules under `Externals/`, among
    them prebuilt Qt and FFmpeg for Windows, which retroZ never needs.
  - **Data:** `Data/Sys/` holds about 2,600 files (game settings INIs, shaders, Wii and
    GameCube data, the free DSP ROM replacements, title databases). Dolphin can't run without
    it.
- **Upstream is not a libretro core.** Dolphin has a Qt frontend and a NoGUI one, both of which
  own the emulation thread.
- **The libretro fork:** `github.com/libretro/dolphin` is the libretro core RetroArch ships
  (`dolphin_libretro`). It is actively maintained and merges upstream release tags within days:
  2609a and 2609b were merged on 2026-11-30. Compared with upstream 2609b it is 481 commits
  ahead, 0 behind:
  - **The adapter:** `Source/Core/DolphinLibretro/` and `Externals/libretro-common`, about
    22,000 lines. It covers booting, options (118 option keys), input, audio, the GL, Vulkan
    and D3D video contexts, file access through libretro's VFS, and logging.
  - **Patches to Dolphin itself:** 202 upstream files, about 3,900 lines added. Much of that is
    for platforms retroZ doesn't target (Switch, UWP/Xbox, iOS, webOS). The parts retroZ needs
    can't be avoided, though:
    - `Core/Core.cpp` runs the emulation thread from `retro_run` instead of Dolphin's own
      thread.
    - `BootManager.cpp` finds the GameCube IPL.
    - The top-level `CMakeLists.txt` gets a `LIBRETRO` option that turns off Qt, analytics,
      the auto-updater, Discord, RetroAchievements, UPnP, and so on.
- **Already pinned in retroZ:** the libretro buildbot 1.22.2 archive that `cores.lock.json`
  pins already contains `dolphin_libretro.so`, built 2025-11-19.

### What the core asks of a frontend

From the fork's adapter at its current `master`:

| Interface | Used for | retroZ today |
| --- | --- | --- |
| `need_fullpath`, extensions `elf dol gcm iso tgc wbfs ciso gcz wad wia rvz m3u` | Discs are opened by path, never loaded into memory | Supported (`Content.cpp`), with the 256 MB staging limit |
| `SET_HW_RENDER`: GL core 3.3+ or compatibility, GLES 3.x, Vulkan, D3D11/12 | Rendering | GL core and compatibility (M7), and Vulkan on macOS (E12.8) |
| `GET_PREFERRED_HW_RENDER` | Picks the API | Supported (GL core) |
| `SET_AUDIO_CALLBACK`, `SET_FRAME_TIME_CALLBACK` | Audio from Dolphin's own timing | **Missing** |
| `GET_SYSTEM_DIRECTORY`, `GET_SAVE_DIRECTORY`, `GET_CORE_ASSETS_DIRECTORY` | `Sys` comes from `<system>/dolphin-emu/Sys`, else the assets directory; `User` from `<save>/User` | System and save directories exist; **assets directory missing** |
| `SET_CORE_OPTIONS_V2` (with categories) | About 118 options | Supported; categories need checking against the CORE OPTIONS window |
| `SET_DISK_CONTROL_EXT_INTERFACE` | Two-disc GameCube games | Supported (GAME → DISC) |
| `SET_MEMORY_MAPS`, `retro_cheat_set` | Cheat search and Gecko/Action Replay codes | Memory maps supported (Q1); GameCube code formats missing |
| `SET_SERIALIZATION_QUIRKS`, `retro_serialize` | Large, version-specific savestates | Quirks **missing** |
| `RETRO_DEVICE_JOYPAD`, `ANALOG` (with analog buttons) | GameCube pad, Classic Controller | Supported (N64 work) |
| `RETRO_DEVICE_POINTER`, `MOUSE`, `LIGHTGUN`, `KEYBOARD` | The Wii Remote's IR pointer, hotkeys | Pointer supported (DS); the others **missing** |
| `GET_SENSOR_INTERFACE` | Wii Remote tilt and motion from a gamepad's gyro | **Missing** |
| `GET_RUMBLE_INTERFACE` | Rumble | Supported |
| `SET_CONTROLLER_INFO`, `retro_set_controller_port_device` | GameCube pad, Wii Remote, Nunchuk, Classic | Info read; **no way to choose a device** (CONFIG → DEVICES isn't built) |

---

## 2. Decisions

Each decision says what was rejected and why, so it can be changed before work starts.

1. **The submodule is the libretro fork, pinned to the commit that carries a chosen upstream
   tag.** *(Decided 2026-12-03.)*
   - **Why the fork:** Dolphin upstream has no libretro core. Making one means the fork's
     threading changes to `Core.cpp`, so the choice is who maintains that patch series. The
     libretro team already does, and merges every release tag. Its history contains every tag
     it has merged, so "Dolphin 2609b" names an exact commit in it (section 4.2).
   - **"Any tag" includes tags the fork hasn't merged yet.** The update tool merges the tag
     itself in that case (section 4.4). That needs a fork of `libretro/dolphin` that retroZ
     can push to, since a submodule's commit must be fetchable by everyone who clones retroZ.
   - **That fork is created only when an update first needs it.** *(Decided 2026-12-03.)*
     Until then the submodule points at `libretro/dolphin` directly. The first `--merge`
     update creates the fork, for example under the retroZ repository's GitHub owner, and
     moves the submodule's URL to it. The next update after the libretro fork merges the tag
     itself moves the URL back.
   - **Rejected: upstream as the submodule, plus retroZ's own adapter and patch series.** That
     would mean rebasing about 3,900 lines of patches to Dolphin internals, which change every
     release, and maintaining 22,000 lines of adapter alone. It remains the fallback if the
     fork is ever abandoned (section 7).
   - **Rejected: Dolphin built into retroZ directly, not as a libretro core.** It breaks
     retroZ's architecture (`plan.md` §3.1: emulation is done by libretro cores, one loaded at a
     time). Savestates, cheats, the GUI overlay and the input layer would all need a second
     path.
   - **Rejected: only the buildbot's binary.** It can't be moved to a chosen tag, rebuilt with
     fixes, or built for every target retroZ ships. It is still useful as the first spike
     (E12.1).

2. **The source lives at `cores/dolphin/source`**, a new top-level `cores/` directory for cores
   retroZ builds itself:
   - `cores/dolphin/source/`: the submodule.
   - `cores/dolphin/options.cmake`: the build's settings, a CMake initial-cache file (`-C`)
     that the install script and packaging share.
   - `cores/dolphin/dolphin.lock.json`: the pinned tag and commits.
   - `cores/dolphin/externals.txt`: the `Externals/` submodules the build needs.
   - `cores/dolphin/UPDATING.md`: section 4 of this plan, kept current.

   **Rejected: `third_party/`.** It holds small vendored libraries that are compiled into
   retroZ. A core is a separate program with its own license and build, loaded at run time.

3. **The clone stays small.**
   - **Shallow:** the submodule is shallow (`shallow = true` in `.gitmodules`), and the build
     initializes only the `Externals/` submodules in `externals.txt`, also shallow. That skips
     Qt, FFmpeg-bin, gtest, libadrenotools and the other platform extras.
   - **Full history only when needed:** a full history is needed only to resolve a tag
     (section 4.2). The update tool does that in a temporary blobless clone
     (`--filter=blob:none`), never in the submodule.

4. **Dolphin is installed by a script, `tools/install-dolphin.py`, not built by retroZ's CMake.**
   *(Decided 2026-12-03, replacing an `ExternalProject_Add` build behind
   `RETROZ_BUILD_DOLPHIN`.)*
   - **For players with a checkout:** one command after cloning installs GameCube and Wii
     support. Building retroZ never needs Dolphin, and a plain clone doesn't download it.
   - **How it builds:** it runs Dolphin's own CMake on `cores/dolphin/source`, with
     `cores/dolphin/options.cmake`. It builds into `build/dolphin/<build type>`, outside
     retroZ's build trees.
   - **Why Dolphin's own CMake, not a subproject of retroZ's:** Dolphin expects to be the
     top-level project (it uses `CMAKE_SOURCE_DIR`), needs C++23 and its own warning
     settings, and must not inherit retroZ's `-Werror`.
   - **One build path:** developers, CI and packaging all use the script. Packaging passes
     `--install-to <staging dir>` instead of installing for the current user.
   - **Developers:** retroZ's dev presets never build Dolphin, so a fresh clone stays fast.
     A developer who wants it runs the script like anyone else.
   - **ccache:** the build uses ccache when it's found.

5. **GameCube and Wii are two systems sharing one core**: `SystemId::GameCube` and
   `SystemId::Wii`.
   - **Why two:** they have different BIOS entries, input defaults and save folders, and the
     LOAD GAME window, messages and logs can say which one it is.
   - **Detection:** by disc header magic (section 5), not by extension alone, since `.iso`,
     `.m3u` and `.elf` are shared with other systems or with each other.

6. **Dolphin's data is shipped beside the core, not copied into the user's BIOS folder.**
   - **The problem:** the fork looks for `Sys` in `<system>/dolphin-emu/Sys` first, and
     retroZ's system directory is the user's BIOS folder.
   - **The fix:** retroZ answers `GET_CORE_ASSETS_DIRECTORY` with the directory bundled next to
     the core. A small change to the fork prefers that directory when it contains `Sys`. It
     goes upstream to `libretro/dolphin` as a pull request (RetroArch gains from it too).
   - **Fallback while that's pending:** retroZ copies `Sys` into
     `<system>/dolphin-emu/Sys` on first use. The copy is stamped with the lock's commit and
     refreshed when it changes.

7. **OpenGL first, Vulkan next.**
   - **First:** the core runs on retroZ's existing GL core path on Linux and Windows.
   - **Then:** Vulkan HW render, already in `plan.md` §6's backlog, becomes part of this
     milestone (E12.8). It's needed because Dolphin's GL backend isn't expected to run under
     macOS's GL 4.1 (to be confirmed in E12.1). It also performs better on Linux and Windows.

8. **No Nintendo files ship, and none are needed.** Dolphin boots games without a GameCube IPL
   or a Wii NAND. Both stay optional in CONFIG → BIOS, like the DS BIOS.

9. **Savestates are tied to the Dolphin version.**
   - **The risk:** Dolphin's states don't load across versions. retroZ already records the core
     version in its state header.
   - **What changes:** on a mismatch, it refuses to load the state with a message
     ("STATE IS FROM DOLPHIN 2606."), rather than letting the core fail.
   - **Release notes:** `UPDATING.md` tells packagers to say so in the release notes. Memory
     cards and Wii saves are unaffected.

---

## 3. Epics and stories

Sizes as in `plan.md` §4.4. E12.1 comes first and can change the rest. E12.2 and E12.3 come
next, in that order. E12.4 to E12.7 can then proceed in parallel. E12.8 is needed for macOS,
and E12.9 and E12.10 finish the milestone.

### E12.1 Spike with the buildbot core (S)

**S12.1.1** As a developer, I want to know what breaks before building anything.
Done on Linux on 2026-12-03, except a Wii title and the Mac check. The findings are in
[dolphin-spike.md](dolphin-spike.md).

- [x] Use the buildbot 1.22.2 `dolphin_libretro.so` from the archive `cores.lock.json`
  already pins, for Linux x86_64, with a `Sys` tree taken from the matching fork commit
  (`fd1aca3a`).
  - **Not shipped:** it isn't added to the bundled cores. Releases ship Dolphin only once the
    source build (E12.3) lands. *(Decided 2026-12-03.)*
- [x] Boot a GameCube homebrew title through `retroz <file>` (`loop.dol`, which
  `tools/make-test-roms.py` now writes), and log every environment call retroZ answers with
  false: only `GET_CORE_ASSETS_DIRECTORY`.
- [ ] The same with a Wii title. This needs E12.10's Wii ELF.
- [x] Record the following in `docs/dolphin-spike.md`:
  - which missing interfaces block booting and which only degrade it
  - GL version, frame pacing, audio, the GUI over the HW frame, savestates
  - pausing with Esc while Dolphin's CPU thread runs in dual-core mode

  Audio needs a real game: the test DOL is silent, and the container has no sound device.
- [ ] Confirm or refute decision 7's macOS GL assumption on a Mac.
- [x] Find the oldest upstream tag the fork's history supports. It contains every release from
  5.0 to 2609b except the 2606a hotfix. The update tool refuses tags older than 2412 until
  E12.3 shows which older ones still build.
- [x] **Fixed on the way:** retroZ called `retro_serialize_size` outside the core's GL
  context. `retroz_gl_tests` now checks this.

### E12.2 The submodule and the update tool (M)

Done on 2026-12-03, except `--push`, which needs the retroZ-owned fork that's only created
when first needed.

**S12.2.1** As a developer, I want Dolphin's source in the repo at a known version.
- [x] Add `cores/dolphin/source` as a shallow submodule of `libretro/dolphin`, at the commit
  for the current release tag: 2609b, the fork's `ef51acdf` (2026-12-03). It's a 16 MB
  download; none of Dolphin's own submodules are fetched.
- [x] Add `cores/dolphin/dolphin.lock.json`. Its fields:
  - `tag`: the upstream release tag
  - `tag_object` and `tag_commit`: what that tag points to upstream
  - `commit`: the submodule commit
  - `commit_date`
  - `remote`: the submodule's URL
  - `externals`: the `Externals/` submodule paths and commits the build uses
  - `sys_tree`: the git tree hash of `Data/Sys`
- [x] Add `cores/dolphin/externals.txt`, the `Externals/` submodules the build needs, and a
  helper that initializes exactly those, shallow (in `update-dolphin.py`). The list is empty
  until E12.3's first configure run shows what CMake uses.

**S12.2.2** As a developer, I want to move Dolphin to any release tag with one command.
- [x] `tools/update-dolphin.py <tag>` does section 4's steps. Tested by moving 2609b → 2609a
  → 2609b, and on the refusals: an old tag, a non-release tag, a missing tag, and a tag the
  fork doesn't carry.
  - **Its other modes:**
    - `--check` (for CI): the submodule, the lock and the tag agree.
    - `--list`: the release tags, and which ones the fork has merged.
    - `--merge`: section 4.4, when the fork hasn't merged the tag. Tested by merging 2606a,
      which the fork never took, onto the fork's 2606 commit. It merged cleanly; the result
      has 2606 and 2606a and not 2609, and a second run reuses the work clone. **`--push` is
      untested** until the retroZ-owned fork exists.
  - **Standard library only:** it is plain Python with no dependencies, like
    `tools/fetch-cores.py`, and runs on all three OSes.
- [x] `cores/dolphin/UPDATING.md` holds section 4, including the manual git commands, so an
  update can be done or checked without the tool.
- [x] The checks:
  - **Every push:** the "Dolphin pin" job in `ci.yml` runs `update-dolphin.py --check`.
  - **Every build:** CTest runs `--check --offline` as `dolphin_lock`. It skips (code 77)
    where git can't read the checkout, such as a read-only mount owned by another user.
  - **Weekly:** `dolphin-tags.yml` runs `--list --newer` and opens an issue for a newer release
    tag, unless one is already open.

### E12.3 Installing the core from a checkout (L)

Started 2026-12-03. Done on Linux, including the Ubuntu 22.04 packaging container:
`tools/install-dolphin.py` fetches, builds and installs the 2609b core, and retroZ finds it,
copies `Sys` and boots the test DOL at full speed. CI jobs for all three OSes are written but
haven't run on GitHub yet. Still to do: Windows, macOS, Clang, and retroZ's messages about a
missing or stale core.

**S12.3.1** As a player with a retroZ checkout, I want one command to install GameCube and Wii
support.
- [x] `tools/install-dolphin.py`, a Python script for Linux, Windows x64 and macOS:
  1. **Checks what's needed first** and stops with a clear list of what's missing:
     - Git, CMake 3.25+ and a C++23 compiler (GCC 13+, Clang 17+, Xcode 15+,
       or MSVC 19.51.36252+ and Windows SDK 10.0.22621+).
     - Ninja. The default Windows build uses the Visual Studio 2026 generator
       with CMake 4.2+ instead.
     - on Linux, the headers the build needs

     It prints the package manager command for the distribution (Debian/Ubuntu, Fedora,
     Arch) and never installs system packages itself.
  2. **Fetches the pinned source:** the submodule and the `Externals/` in `externals.txt`,
     shallow, and checks them against `dolphin.lock.json`. About 16 MB plus 200 MB.
  3. **Configures and builds** with `options.cmake`, in `build/dolphin/<build type>`. It
     reports the time taken, and a second run only rebuilds what changed.
  4. **Installs** into retroZ's user core folder, which retroZ already searches first:
     - **Linux:** `~/.local/share/retroZ/retroZ/cores` (`$XDG_DATA_HOME` is honoured)
     - **Windows:** `%APPDATA%\retroZ\retroZ\cores`
     - **macOS:** `~/Library/Application Support/retroZ/retroZ/cores`

     (SDL's preference folder is `<org>/<app>`, hence the doubled name.) It installs:
     - `dolphin_libretro.<ext>`
     - `dolphin-emu/Sys/` beside it
     - `dolphin_libretro.json`, recording the lock's tag and commit, the build type and when
       it was built
- [x] **Measured on Linux** (24 threads): a first build takes 1m52s. A rerun with nothing
  changed rebuilds in under a second.
- [x] **Its options:**
  - `--install-to DIR`: a different folder (packaging stages with this)
  - `--build-type Release|RelWithDebInfo|Debug`
  - `--jobs N`
  - `--arch arm64|x86_64` (macOS)
  - `--uninstall`: removes what it installed, listed in `dolphin_libretro.json`
  - `--check`: says whether the installed core matches the checkout's pin, without building
  - `--build-dir DIR`
- [ ] `--uninstall` leaves the copy of `Sys` that retroZ made in the system folder (decision
  6's fallback), since the script doesn't know where that folder is configured to be. Either
  retroZ removes the copy when the core beside it is gone, or the copy goes away once the fork
  reads `Sys` from the assets directory.
- [x] After `git pull` moves the pin, running the script again rebuilds and reinstalls.
  `--check` uses the stamp file to say whether the installed core is out of date.
- [ ] retroZ says what to do when Dolphin isn't installed. Opening a GameCube or Wii game
  without the core shows "GAMECUBE NEEDS DOLPHIN: RUN TOOLS/INSTALL-DOLPHIN.PY." (or WII),
  and logs the full command. With a core that doesn't match the checkout's pin, it logs a
  warning.
- [ ] The README's build section and `cores/dolphin/UPDATING.md` describe the script. Updating
  Dolphin becomes `update-dolphin.py <tag>`, then `install-dolphin.py`.

- [x] `tools/install-dolphin-nightly.py` is the alternative for players who don't want to compile:
  it downloads libretro's latest nightly core and the matching `Sys`. The pinned source build
  stays the version retroZ is tested with, and what packages will bundle.

**S12.3.2** As a player, I want the core to build on my OS.
- [ ] Linux: GCC 13 or later and Clang, on this machine, and inside the Ubuntu 22.04
  packaging container. **Done with GCC 16 on Arch/CachyOS, and with GCC 13 in the Ubuntu
  22.04 container;** Clang is still to do.
  - **Bundled only:** the build uses bundled libraries (`USE_SYSTEM_LIBS=OFF`), so the core
    runs anywhere retroZ's AppImage does.
  - **Turned off, found on the first configure:** BlueZ (real Wii Remotes are backlog Q10),
    udev's hardware database, libsystemd's watchdog hook, and minizip-ng picking up the
    system's zlib-ng.
  - **Kept:** the system libraries the core still needs, which `ldd` lists. That's only libudev
    (from the bundled libusb or hidapi), besides the C and C++ runtimes. The buildbot core
    also needed X11, EGL, libusb and liblzma. To be recorded in `docs/packaging.md`.
  - **Size:** the core is 29 MB, Release, unstripped.
- [x] Windows: built the x64 core with MSVC 19.53, Windows SDK 10.0.26100,
  Ninja and `/MT`. The installer fetches the `Externals/wil` Git submodule and
  installs the DLL with its matching Sys assets. GameCube and Wii homebrew each
  ran for 300 frames on native Radeon OpenGL and Mesa llvmpipe.
  [Build and playback evidence](../backlog-windows.md#windows-dolphin-qualification)
- [ ] macOS: the current machine's architecture by default. Packaging builds arm64 and x86_64
  separately and joins them with `lipo`.
- [ ] CI runs the script on each OS: the `Dolphin core` jobs in `ci.yml` (added 2026-12-03).
  - **Caching:** the installed core is cached by the lock, `options.cmake`, `externals.txt`
    and the script, so a cache hit skips the Dolphin build.
  - **On Linux:** the job builds retroZ and runs `packaging/linux/dolphin-smoke-test.sh` under
    Xvfb. That runs the GameCube test DOL for 300 frames with OpenGL, and checks the core came
    from the install folder and found its `Sys`.
  - **On Windows:** the job builds with x64 MSVC and runs both probes with Windows
    Mesa llvmpipe. The hosted Windows job passed both probes.
    [Windows Dolphin CI run](https://github.com/s4njee/retroZ/actions/runs/52514331290/job/162467630076)
  - **Still to do:** record the cold build times in `docs/packaging.md` and verify the hosted
    macOS build. The Windows and macOS Dolphin jobs are experimental.
- [x] The packaging container builds it too, opt-in: `build-in-container.sh` with
  `WITH_DOLPHIN=1`. **Tested in `ubuntu:22.04` on 2026-12-03:** the whole packaging run, with
  retroZ's tests, the AppImage and its smoke test, took 5 minutes. The core built with GCC
  13.4 in 1m31s, needs glibc 2.34 at most and only libudev beyond the C and C++ runtimes, and
  ran the GameCube test program. It builds with the container's GCC 13, reports the libraries and glibc
  the core needs, and runs the smoke test.
  - **Fetch first:** the container mounts the checkout read-only, so `install-dolphin.py`
    gained `--fetch-only` (run on the host) and `--no-fetch` (in the container, checking the
    fetched source without writing to it).
  - **Not in the AppImage yet:** the core is left out until E12.9 collects its licenses.

**S12.3.3** As a packager, I want only what's needed in the binary.
- [x] `options.cmake` turns these off: Qt, NoGUI, tests, the CLI tool, analytics, the
  auto-updater, Discord, RetroAchievements, UPnP, LLVM, frame-dump encoding and evdev. The
  fork's `LIBRETRO` option does most of this. The script checks the CMake cache after
  configuring and fails if any is on.
- [x] mGBA (Game Boy Advance link to the GameCube) stays off. The link is in the backlog as
  [Q11](backlog.md#q11--game-boy-advance-link-for-the-gamecube). *(Decided 2026-12-03.)*
- [ ] Record the core's size, stripped, for each OS.

### E12.4 Frontend support for the core (L)

Done on 2026-12-03, except the microphone. With the pinned core, retroZ now declines only two
calls: subsystems and the microphone.

**S12.4.1** As a developer, I want retroZ to answer every interface the core uses.
- [x] `SET_AUDIO_CALLBACK` and `SET_FRAME_TIME_CALLBACK`: **not needed.** The core's default
  audio mode ("Sync - per frame") pushes samples every frame like any other core. The callback
  mode is a core option, and when retroZ declines the callback the core falls back to pushing
  samples. Supporting it is left for if anyone needs it. *Since SX1.3 in
  [expansion-backlog.md](../expansion-backlog.md) retroZ accepts both, so the option's "Async" mode now takes effect;
  it has not been tried with a real disc.*
- [x] `GET_CORE_ASSETS_DIRECTORY`: the core's own directory (decision 6).
- [x] Decision 6's fallback: when a core ships data beside itself that it reads from the system
  folder, retroZ copies it there before starting the core (`src/emu/CoreAssets.h`). Only
  Dolphin's `dolphin-emu/Sys` is in the table so far. A marker file records the source and
  the installed version, so the copy happens once per version and replaces the old one whole.
- [x] `GET_TARGET_REFRESH_RATE` (the display's) and `GET_TARGET_SAMPLE_RATE` (the default
  audio device's, from `audio::defaultDeviceSampleRate()`). Dolphin now mixes its audio at the
  device's rate.
- [x] `GET_MICROPHONE_INTERFACE`: shared with the DS's microphone item (E10.2) and done in SX1.4
  of [expansion-backlog.md](../expansion-backlog.md). Dolphin's own microphone options turn it on; not tried with a
  real disc.
- [x] `SET_SUBSYSTEM_INFO`: Dolphin's subsystems. retroZ doesn't offer subsystems and keeps
  declining it.
- [x] `SET_SERIALIZATION_QUIRKS`: recorded (`Session::serializationQuirks()`), and retroZ
  reports that state sizes may vary, since it asks for the size each time.
  - **Found on the way:** the call shares the number 44 with `SET_HW_SHARED_CONTEXT`, which
    carries the EXPERIMENTAL flag. retroZ compared calls without that flag, so Dolphin's quirks
    were being answered as a shared-context request. The two are now told apart.
- [x] **Rewind and big states:** the first rewind state over 32 MB turns rewind off for that
  game, with a log line. Pressing rewind then shows "REWIND IS OFF: THIS GAME'S STATES ARE TOO
  BIG." An N64 state is about 16 MB and Dolphin's about 88 MB. Rewind is only on while a
  rewind key is bound, which isn't the default.
- [x] `RETRO_DEVICE_MOUSE` (movement since the last poll, five buttons, the wheel),
  `RETRO_DEVICE_LIGHTGUN` (the pointer's position, and the mouse buttons as trigger, reload and
  aux A) and `RETRO_DEVICE_KEYBOARD` (the keys libretro names).
  - **Who gets the mouse:** player 1. Dolphin aims the Wii Remote with the pointer, binds the
    mouse buttons to A and B, and binds the middle one to a Nunchuk shake.
  - **Closing the GUI:** whatever the mouse did while it was open is dropped.
- [x] `GET_SENSOR_INTERFACE`: a gamepad's own accelerometer (converted to g) and gyroscope
  through SDL3, turned on when the core asks. Attachments (sub-devices) aren't offered.
- [x] `GET_INPUT_DEVICE_CAPABILITIES`: joypad, analog, mouse, pointer, light gun and keyboard.
- [x] Unit tests: in `test_session.cpp` (the calls), `test_input.cpp` (mouse, light gun, key
  mapping) and `test_speed.cpp` (rewind's size limit).

**S12.4.2** As a player, I want Dolphin's settings in CORE OPTIONS.
- [x] Options v2 categories appear as headings in the list, in the order the core declares
  them, after any options without one. The cursor skips headings, and moving to an option keeps
  its heading in view.
  - **Under a heading:** options use the short name and help the core gives for categorized
    menus ("DSP HLE" rather than "Audio > DSP HLE").
  - **Values:** they show their labels ("HLE (Fast)" rather than a raw value).
  - **Checked with the real core:** Dolphin's whole list scrolls in the Xvfb container.
  - **Golden image:** `window_core_options_categories`.
- [x] Options that need a restart: an option whose help mentions a restart ("Requires core
  RESTART.") shows "LOAD THE GAME AGAIN FOR THIS TO TAKE EFFECT." when changed. The help line
  under the list already shows the note.

**S12.4.3** As a player, I want to set a 3D core's internal resolution in VIDEO, not hunt for it
in CORE OPTIONS. *(Decided 2026-12-03.)*
- [x] VIDEO gets a third tab, **3D**, after MODES and FILTERS. It lists the core's
  internal-resolution choices with their own labels ("1x Native (640x528)" … "12x Native
  (7680x6336) for 8K"), with the cursor bar on the current one.
  - **Golden images:** `window_video_3d` (with Dolphin's option) and `window_video_3d_none`.
  - **Updated goldens:** `window_video_modes`, `window_video_filters` and Blackbird's VIDEO
    show the new tab.
- [x] Which option is the internal resolution comes from `systems::internalResolutionOptionKeys()`.
  The keys are read from the cores themselves: `dolphin_efb_scale`,
  `swanstation_GPU_ResolutionScale`, `beetle_psx_hw_internal_resolution` and
  `mupen64plus-EnableNativeResFactor`. So PSX and N64 get the tab too.
- [x] Choosing a value, by clicking a row or with Up and Down, sets the core option through the
  same path as CORE OPTIONS, so it's remembered per core and shows there too. The tab says
  "ALSO IN CONFIG > CORE OPTS." None of the four options asks for a restart.
- [x] Without a game, or with a core that isn't in the table, the tab says "NO 3D CORE LOADED."
  (greyed) over an empty list.
- [x] The frame grows with the internal resolution. **Checked with the real core:** choosing 3x
  made Dolphin's frame 1920×1584 once the game resumed, with the GUI still over it. Unit tests
  cover the tab's keys, clicks and the host path. A frame-size test needs a 3D core in CI, so
  it waits for E12.10's test DOL to draw something.

### E12.5 Systems, content and the LOAD GAME window (M)

Done on 2026-12-03, except an unclean-exit check (it needs a real game) and the DSP ROM rows.

**S12.5.1** As a player, I want GameCube and Wii games recognized however they're packed.
- [x] `SystemId::GameCube` and `SystemId::Wii`, with `dolphin_libretro` as their only core.
  Both count as 3D systems for the GUI's backdrop and VIDEO's 4:3 option.
- [x] Detection reads at most the first 64 KB, never the whole file (`systems::systemFor`):

  | Kind | How |
  | --- | --- |
  | Plain disc image (`.iso`, `.gcm`) | GameCube magic `C2339F3D` at 0x1C; Wii magic `5D1C9EA3` at 0x18 |
  | RVZ, WIA | the disc type at 0x48: 1 GameCube, 2 Wii |
  | GCZ | magic `B10BC001` (little-endian), then the sub-type: 0 GameCube, 1 Wii |
  | CISO | the disc's first block, at 0x8000 |
  | WBFS, `.wad` | Wii |
  | `.dol`, `.elf` | GameCube unless the code reads HID4 (`mfspr`), Dolphin's own test for Wii homebrew |
  | `.tgc` | GameCube |
  | `.m3u` | The first entry's system; PSX keeps its `.m3u` files |

  **Shared extensions:** `.iso` and `.m3u` still mean PlayStation when the header doesn't say
  otherwise. Before this, a file whose extension retroZ knew was never sniffed. Now any
  extension several systems share is settled by the header, and the file keeps its own
  extension, so a disc is never copied or renamed.
- [x] No staging, zip extraction or soft-patching for these systems: their formats are disc
  images, which patches skip. Opening a disc in a `.zip` says "GameCube discs can't be opened
  from a .zip: unzip it first".
- [x] Unit tests for every format's detection, with tiny synthetic headers written by the test.
  Also tested: playlists and the zip message (`test_systems.cpp`, `test_content.cpp`).
- [x] **Checked in the app:** `retroz loop.dol`, with no `--core`, is recognized as GameCube
  and runs with the installed core.

**S12.5.2** As a player, I want to see game titles in the LOAD GAME window.
- [x] For plain GameCube and Wii images (`.iso`, `.gcm`), the window's internal-name mode (ZSNES's
  SNES HEADER NAME) shows the disc's title at 0x20. Containers and other files show the file
  name (`test_file_list.cpp`).

**S12.5.3** As a player, I want my saves where retroZ keeps saves.
- [x] Dolphin's `User` folder is `<saves>/<gamecube or wii>/User`. This comes from the systems'
  save subfolders, and was checked in the app.
  - **GameCube:** memory cards (GCI folders, Dolphin's default)
  - **Wii:** the NAND with game saves
- [x] retroZ's own SRAM file isn't used for these systems: the core has no SRAM, and none was
  written.
- [ ] Check what an unclean exit loses. This needs a real game that saves.

**S12.5.4** As a player, I want clear BIOS handling, even though nothing is required.
- [x] CONFIG → BIOS lists the GameCube IPL for each region as optional, where the core looks for
  them: `dolphin-emu/Sys/GC/<USA|EUR|JAP>/IPL.bin` in the BIOS folder.
  - **Lookup:** case-insensitive for each folder in the path.
  - **The window:** shows them as `USA/IPL.BIN` with a line saying where they go. It is now 13
    rows long, at 9 pixels a row, and starts at row 20. Goldens `window_bios_*` updated.
  - **MD5:** any dump counts, as with the DS firmware. There are several IPL revisions per
    region, and retroZ has no checked list of their hashes yet.
- [x] **Survives updates:** an IPL the player puts in the `Sys` copy survives updates. The copy's
  marker lists the files retroZ copied, so anything else in the folder is the player's and is
  kept when a new Dolphin's `Sys` replaces the old one (`test_core_assets.cpp`).
- [ ] The DSP ROMs (`dsp_rom.bin`, `dsp_coef.bin`): left out for now. Dolphin ships free
  replacements in `Sys/GC`, uses HLE by default, and a player's own ROMs would have to go in
  the `User` folder, which isn't in the BIOS folder.
- [ ] A note that a Wii system menu comes from installing a `.wad`. There's no room left in the
  window; it goes in the user docs (E12.9).

**Also done here (from E12.3):**
- **A missing core:** opening a GameCube or Wii game without Dolphin installed says so, with
  the command to install it (`python3 tools/install-dolphin.py`) and where the core goes. As
  with every core error, this is a dialog as well as the log.
- **A stale core:** retroZ is built knowing its checkout's pinned commit, read from
  `dolphin.lock.json` by CMake. Loading a Dolphin core that `install-dolphin.py` installed from
  another commit logs a warning saying to run the script again.
- **Cheat codes:** Gecko and decrypted Action Replay codes (two 8-digit words a line) are
  accepted for both systems. CHEAT SEARCH over Dolphin's memory is still E12.7's.

### E12.6 Controllers (L)

Done on 2026-12-03, except trying a Wii game with each controller (there's no Wii test program
yet; the Wii device list was checked with Dolphin's own tables).

**S12.6.1** As a player, I want a GameCube controller on my gamepad.
- [x] The default mapping is Dolphin's own, which already matches the plan:
  - **Analog:** main stick and C-stick on the two sticks; L and R on the analog triggers, with
    the click past full press. retroZ passes trigger travel as `RETRO_DEVICE_INDEX_ANALOG_BUTTON`.
  - **Buttons:** A, B, X, Y and Start; Z on the right shoulder.
- [x] Keyboard bindings for everything the GameCube pad has. `config::Control` gained L2, R2,
  L3, R3 and the four right-stick directions (`l2`, `right_stick_up`, ... in `[playerN]`). The
  INPUT window's MORE KEYS check box swaps the TURBO and DIAGONALS boxes for them, and opens on
  that page when the core names any. A bound L2 or R2 is a full pull. Player 1's defaults: Q and
  W for L2 and R2, I, K, J and L for the C-stick. (This also closes the DS's L2/R2/L3/R3 item
  from E10.2.)
- [x] Rumble works (existing interface; Dolphin's rumble motor per port).

**S12.6.2** As a player, I want to play Wii games with a mouse and a gamepad.
- [x] CONFIG → DEVICES is a real window (golden images `window_devices` and
  `window_devices_no_game`), 250×188 to fit Dolphin's list. For each port it picks one of the
  core's device types (`SET_CONTROLLER_INFO`, kept by `Session`), saved as `core_device` with
  the system's input settings and applied once the game's input profile is loaded:
  - GameCube Controller
  - Wii Remote (upright or sideways), + Nunchuk, + Classic Controller (or Pro), each with or
    without MotionPlus
  - None, which retroZ adds as RetroArch does
  - Not Dolphin's "Real WiiMote": subclasses of `RETRO_DEVICE_NONE` aren't listed.
- [x] The Wii Remote's pointer (IR) follows the right stick by default, or the mouse over the
  picture with Dolphin's "Wiimote IR Mode" set to the mouse (libretro's pointer, player 1).
  Shake is R2 or the middle mouse button; tilt is on the left stick, and the gamepad's gyro and
  accelerometer (S12.4.1) move the remote's motion sensors.
- [x] Sideways Wii Remote and Nunchuk layouts follow the core's own mappings; retroZ doesn't
  invent its own. Its button names show in the INPUT window.
- [x] The mouse also reaches any port whose chosen device is a mouse, light gun or pointer (a
  SNES core's Super Scope in port 2), not only port 1.
- [ ] Play a Wii game with a Wii Remote + Nunchuk and with a Classic Controller.
- [ ] **Out of scope:**
  - real Wii Remotes over Bluetooth, which are in the backlog as
    [Q10](backlog.md#q10--real-wii-remotes) *(decided 2026-12-03)*
  - the GameCube adapter for Wii U (USB passthrough)

### E12.7 Savestates, cheats and discs (M)

**S12.7.1** As a player, I want savestates to work, and to fail clearly when they can't.
- [ ] Save and load in every slot, with thumbnails read back from the HW frame.
- [x] A state from another Dolphin version is refused with a message (decision 9).
- [ ] Measure saving and loading times with a real game. If they stall the frame, save in the
  background as RetroArch does, or document the stall. The spike's test program took 91 ms to
  save and 179 ms to load.
- [ ] Compress large states. The spike's state was 88 MB uncompressed, so ten slots of one game
  would take nearly 1 GB. Use miniz's deflate (already linked) for states over a threshold,
  marked in the state header so old uncompressed states still load.

**S12.7.2** As a player, I want Gecko and Action Replay codes.
- [x] `CheatCodes` checks GameCube and Wii codes:
  - **Gecko:** lines of two 8-digit hex words.
  - **Action Replay:** decrypted codes in the same shape, with `AR:` in front to tell them from
    Gecko's, and encrypted codes in `XXXX-XXXX-XXXXX` form.
  - **Hand-off:** the core's `retro_cheat_set` only knows the codes in its game settings files,
    so retroZ writes the player's to one (`src/emu/DolphinCheats.cpp`). It also turns the core's
    cheats option on by default.
  - **Known limit:** the core's `retro_cheat_reset` also switches off the patches Dolphin has
    built in for a few games. Codes need it, so those patches are off while codes are on.
- [x] CHEAT SEARCH covers the memory the core maps:
  - **GameCube:** 24 MB at `80000000`.
  - **Wii:** that, plus 64 MB of MEM2 at `90000000`.

  A found value is shown as Gecko 8-bit write codes, one per byte, for MEM1.
- [x] `tests/dolphin_core_gl.cpp` runs codes, the RAM and a state through the real core, with
  the test DOL. It needs OpenGL, so it isn't in `test_core_cheats.cpp`.

**S12.7.3** As a player, I want two-disc games to change discs.
- [ ] GAME → DISC changes discs through the core's disk control (existing window). `.m3u`
  playlists load both discs.

### E12.8 Vulkan HW render (L)

**S12.8.1** As a player on macOS, I want GameCube and Wii games to run.
- [x] `RETRO_HW_CONTEXT_VULKAN` on macOS (Linux and Windows are still to do):
  - **The interfaces:** retroZ creates the Vulkan instance and device the core asks for
    (`retro_hw_render_context_negotiation_interface_vulkan`). It hands the core the
    `retro_hw_render_interface_vulkan`.
  - **Presenting:** it presents the core's image under the GUI overlay. The overlay, filters
    and OSD are drawn with Vulkan, or the image is shared into GL through
    `GL_EXT_memory_object` where that's available. Done as sharing, through an `IOSurface`.
  - **Design record:** the choice between the two goes in `docs/hw-render.md`.
- [ ] macOS: MoltenVK, bundled and signed. Linux and Windows: the system loader. Today
  MoltenVK comes from Homebrew. Whether retroZ (GPL-2.0-only) may bundle it (Apache-2.0) is
  not settled.
- [x] `GET_PREFERRED_HW_RENDER` answers what the player chose: CONFIG → VIDEO → 3D has a
  RENDERER setting, with Vulkan as the default where it works.
- [x] The 3D tab lists Dolphin's video settings with presets, and APPLY reloads the game in
  place for those that need it (`src/systems/VideoOptions.cpp`).
- [ ] This is also the backlog's Vulkan path for ParaLLEl-RDP on the N64, which gets its own
  story once this exists.

### E12.9 Packaging and licensing (M)

**S12.9.1** As a player, I want GameCube and Wii in every release.
- [ ] The AppImage, the Windows zip and the macOS app bundle the core and `Sys`. Packaging gets
  them from `tools/install-dolphin.py --install-to <staging dir>`, the same build a checkout
  user gets.
- [ ] The macOS app gets the `allow-jit` entitlement (already planned for dynarecs in
  `plan.md` E8.3) and is checked under hardened runtime. Dolphin's arm64 JIT needs `MAP_JIT`.
- [ ] `packaging/linux/smoke-test.sh` boots the test DOL and the test Wii ELF headless with the
  bundled core. Its containers run with `--shm-size=1g`: Dolphin backs emulated RAM with
  shared memory, and Docker's default 64 MB `/dev/shm` made the spike die with SIGBUS.
- [ ] When the core can't get the shared memory it needs, the player sees a message that says
  so, instead of a crash.
- [ ] The README's system table, `docs/packaging.md`'s core table and `plan.md`'s vision line
  list GameCube and Wii.

**S12.9.2** As a packager, I want every license shipped.
- [ ] Dolphin is GPL-2.0-or-later, which fits retroZ's GPL-2.0 build.
- [ ] Audit every `Externals/` library actually linked and every licensed file in `Data/Sys`
  (for example the GameTDB title databases). Ship each license under
  `licenses/cores/dolphin/`, generated from `externals.txt` so an update can't miss one.
- [ ] Record the audit in `docs/packaging.md`. Settle `plan.md` §8's open GPLv3 question
  before the first release that ships the core.

### E12.10 Tests (M)

**S12.10.1** As a maintainer, I want GameCube and Wii covered without commercial games.
- [ ] `tools/make-test-roms.py` writes:
  - **A GameCube DOL:** a tiny PowerPC program, written from scratch. It sets up the video
    interface, draws a moving pattern into the external framebuffer and counts frames in RAM
    at a known address.
  - **A Wii ELF:** the same program.
- [ ] Headless integration tests. A HW-render core gets SDL's offscreen EGL context in
  `--headless` runs (Mesa llvmpipe in CI). The spike found the buildbot core crashing in
  `retro_run` on its Null backend, which is only tried again with the source-built core. The
  tests:
  - boot both
  - run 300 frames and hash the audio
  - save, load and compare a state
  - poke the frame counter through a cheat and read it back through CHEAT SEARCH's memory map
- [ ] A GL run under Xvfb (Mesa llvmpipe) renders the DOL's pattern and checks it.
- [ ] Labelled `dolphin` in CTest, and skipped (code 77) when the core wasn't built.

---

## 4. Updating Dolphin to any tag

These are the instructions `cores/dolphin/UPDATING.md` will hold. `tools/update-dolphin.py`
automates them.

### 4.1 The short version

```bash
python3 tools/update-dolphin.py --list         # release tags, and which the fork has merged
python3 tools/update-dolphin.py 2609b          # move to Dolphin 2609b
python3 tools/install-dolphin.py               # build and install it
ctest --test-dir build/linux-release -L dolphin
git add cores/dolphin && git commit -m "Dolphin: update to 2609b"
```

The tool prints Dolphin's changelog link for the tag, the core options added and removed
since the last version, and a reminder that savestates from the old version won't load.

### 4.2 What "the commit for tag X" means

An upstream release tag points to a commit in `dolphin-emu/dolphin`. The fork merges that tag
(a commit titled "Merge tag 'X'"), and usually adds libretro fixes on top before the next tag.

retroZ uses **the newest of the fork's own commits that contains tag X and no newer release
tag**. That's tag X with every libretro fix made for it.

- **Own commits:** these are commits in the fork's `master` that aren't in upstream's tagged
  history and that have the libretro core (`Source/Core/DolphinLibretro`). Plain upstream
  commits the fork merged can't be the answer, since they have no core.
- **Not first parents:** the fork often merges a few tags in one pull request; 2609a and 2609b
  came in together. Along `master`'s first parents those tags appear at once, so the answer can
  be a "Merge tag" commit on that request's branch. (E12.2 found this; first parents alone
  showed 2609a as unmerged.)

### 4.3 What the tool does

1. **Resolves the tag upstream.**
   - **The lookup:** `git ls-remote https://github.com/dolphin-emu/dolphin refs/tags/X
     'refs/tags/X^{}'` gives the tag object and the commit it points to.
   - **Refused:** a tag that doesn't exist, isn't a release tag (`YYMM` with an optional
     letter) or is older than the oldest supported one (2412 for now, E12.1).
2. **Finds the fork commit**, in a temporary commits-only clone of `libretro/dolphin`
   (`git clone --filter=tree:0 --no-checkout`).
   - **Fetches** upstream's release tags into it, with upstream as a promisor remote. Without
     that, git fetches the missing trees one request at a time.
   - **Lists the candidates:** the commits descending from the tag
     (`git rev-list --topo-order --ancestry-path <tag commit>..master`), newest first, leaving
     out upstream's tagged history and anything containing a newer release tag.
   - **Picks** the newest one that has `Source/Core/DolphinLibretro`. Checking that fetches a
     few small trees for that commit only.
   - **Time:** about 25 seconds in all. Fetching upstream's `master` as well took minutes, so
     the tool doesn't.
3. **If there's none, stops**, and says the fork hasn't merged X yet. Section 4.4 covers that
   case.
4. **Moves the submodule:**
   - `git -C cores/dolphin/source fetch --depth 1 origin <commit>`
   - `git -C cores/dolphin/source checkout <commit>`
   - Then it initializes the `Externals/` in `externals.txt`, shallow, at the commits the new
     tree records.
5. **Checks the externals list.** If the new tree adds or drops an `Externals/` submodule that
   the build's CMake configure step asks for, it says so; `externals.txt` is updated after a
   configure run confirms it.
6. **Rewrites `dolphin.lock.json`** (S12.2.1's fields).
7. **Shows what changed:**
   - the core option keys added and removed, by running the old and new cores with
     `retroz --dump-core-options` (a small headless helper)
   - whether `Data/Sys` changed (its tree hash)
   - the Externals' licenses that were added or removed (S12.9.2)

### 4.4 A tag the fork hasn't merged yet

`python3 tools/update-dolphin.py X --merge --push <remote>`:

1. **Starts a branch** `retroz/X` from the newest fork commit, in the blobless clone.
2. **Merges** upstream tag X (`git merge --no-ff X`). If there are conflicts, it stops and leaves
   the clone for a person to finish. The conflicts are almost always in the files the fork
   patches (`Core/Core.cpp`, `BootManager.cpp`, CMake files), and the fork's own previous
   merge commits show how each was resolved before.
3. **Builds and tests** (`-L dolphin`).
4. **Pushes** `retroz/X` to `<remote>`, the retroZ-owned fork of `libretro/dolphin`. That
   fork doesn't exist until the first update needs it (decision 1): create it on GitHub as a
   fork of `libretro/dolphin` before running `--merge` the first time. Then the tool points
   the submodule's URL at that remote (`.gitmodules` and `git submodule sync`) and continues
   from step 4 of section 4.3.
5. **Hands the merge back:**
   - **Upstream:** the merge is offered to `libretro/dolphin` as a pull request.
   - **Switching back:** once the fork merges the tag itself, the next update switches the
     URL back to `libretro/dolphin`, and the retroZ branch is no longer needed.

### 4.5 Going back to an older tag

The command is the same: `update-dolphin.py 2606a` finds the fork commit for 2606a as above.

- **Savestates:** states made with the newer version won't load; the message from decision 9
  says so.
- **Saves:** memory cards and Wii saves keep working in both directions within Dolphin's own
  compatibility, which Dolphin's release notes describe.

### 4.6 Without the tool

The same steps by hand are in `cores/dolphin/UPDATING.md` ("Without the tool"), kept next to
the submodule so they stay in step with the tool.

### 4.7 What CI checks

- **`update-dolphin.py --check`:**
  - The submodule's commit is the lock's `commit`.
  - The lock's `tag` still resolves upstream to its `tag_commit`.
  - That commit contains the tag and no newer one.
  - `externals.txt` matches the lock.
- **A weekly job:** it reports a newer release tag as an issue. It never updates by itself:
  an update needs the tests and a person.

---

## 5. Exit criteria

- **Installing:** after cloning retroZ, `python3 tools/install-dolphin.py` installs GameCube
  and Wii support on Linux, Windows and macOS, or says exactly what's missing.
- **Booting:** `retroz game.rvz` (or `.iso`, `.gcm`, `.wbfs`, `.ciso`, `.gcz`, `.wia`, `.wad`,
  `.dol`, `.elf`, `.m3u`) boots a GameCube or Wii game with the bundled core, from the command
  line or the LOAD GAME window. Linux and Windows use GL; macOS uses Vulkan.
- **No Nintendo files:** nothing is needed to boot. The IPL and DSP ROMs are optional and shown
  in CONFIG → BIOS.
- **The GUI:** Esc pauses the game and shows the GUI (any theme) over it; leaving resumes it
  with no audio glitch.
- **Controls:** the GameCube pad works on keyboard and gamepad, and the Wii Remote with a mouse
  pointer and gamepad motion. CONFIG → DEVICES picks the controller for each port.
- **Internal resolution:** VIDEO → 3D sets it, and the GUI and filters work at every value.
- **Saves and the rest:** memory cards and Wii saves persist in retroZ's save folder.
  Savestates, Gecko and Action Replay codes, CHEAT SEARCH and disc changes work.
- **Updating:** `tools/update-dolphin.py <tag>` moves to any release tag the fork supports, or
  merges one it doesn't, and CI checks the pin on every push.
- **Packaging:** every release bundles the core, `Sys` and every license. The
  `dolphin`-labelled tests pass on all CI targets.

---

## 6. Order of work

| Step | Epics | Gives |
| --- | --- | --- |
| 1 | E12.1 | Known gaps, and a buildbot core on Linux for testing the rest (never shipped) |
| 2 | E12.2, E12.3 | The source in the repo at a tag of our choosing, installed with one script and built by CI |
| 3 | E12.4, E12.5 | Games boot properly, audio is right, saves are in place |
| 4 | E12.6, E12.7 | Controls, states, cheats, discs |
| 5 | E12.10 | Tests that keep it working through updates |
| 6 | E12.8, E12.9 | macOS, and shipping |

Overall size: about **XL**, several months of focused work. E12.3, E12.6 and E12.8 are the
largest pieces.

---

## 7. Risks

| Risk | Impact | Mitigation |
| --- | --- | --- |
| The libretro fork stops tracking upstream | Updates stop at its last tag | The `--merge` path (section 4.4) keeps updates going on a retroZ branch. In the worst case retroZ owns the patch series (decision 1's fallback), which the fork's history documents. |
| A merge of a new tag conflicts badly | An update takes days | Only update at release tags, not dev builds; reuse the fork's earlier conflict resolutions; wait for the fork when it's close behind. |
| Build time and CI cost (Dolphin is a large C++23 build) | Slow CI, slow releases | Off by default for developers; CI caches by the lock's commit, so most runs don't build it; ccache. |
| Dolphin's GL backend doesn't run on macOS | No macOS support until Vulkan | It runs, but was too slow for Metroid Prime on an M1 Max. E12.8's Vulkan renderer is the one to use there. |
| Threading: Dolphin's CPU and GPU threads against retroZ's single-threaded loop, pausing and GL context sharing | Hangs on pause, races, corrupted frames | Spike it in E12.1; test pausing and resuming, resizing and fullscreen under ASan and TSan with the test DOL. |
| Savestates break across versions | Players lose states after updating | Decision 9's message, and release notes from `UPDATING.md`. |
| Large disc images | Slow detection or memory blow-ups | Detection reads at most 64 KB; no staging or zip extraction (S12.5.1). |
| Licensing of the Externals and `Sys` data | Release blocked | S12.9.2's audit, generated from `externals.txt` so updates are checked too. |
| The fork's VFS and platform patches touch file handling | Odd path bugs on Windows (non-ASCII paths) | Test non-ASCII game and save paths on every OS (E12.10). |

---

## 8. Questions answered

None are open. Answered on 2026-12-03:

1. **The submodule:** the libretro fork (decision 1).
2. **Where `--merge` pushes:** a retroZ-owned fork, created only when an update first needs it
   (decision 1).
3. **Building Dolphin by default for developers:** no. retroZ's build never builds Dolphin; it's
   installed by a script (decision 4).
4. **Shipping the buildbot core before the source build:** no; releases ship Dolphin once E12.3
   lands (E12.1).
5. **Real Wii Remotes:** out of scope here, kept in the backlog as Q10 (E12.6).
6. **GBA link through mGBA:** off, kept in the backlog as Q11 (E12.3).
7. **Internal resolution:** VIDEO gets a 3D tab for it (S12.4.3).
8. **How Dolphin gets onto a player's machine from a checkout:** a script,
   `tools/install-dolphin.py`, that fetches, builds and installs the core (decision 4, E12.3).
