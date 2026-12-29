# retroZ — Expansion Backlog

Where retroZ can grow once the current plans are finished: more systems, more platforms and
the frontend features those need. Items are unscheduled; the table gives the suggested order.

This file doesn't repeat work that is already planned elsewhere:

| Already planned | Where |
| --- | --- |
| PlayStation and N64 verification, Windows and macOS packages, the v1.0 fidelity audit | [plan.md](plan.md) M7, M8, M9 |
| Quality-of-life features: save safety, per-game settings, controller-only play, run-ahead, game-list conveniences, RetroAchievements, real Wii Remotes, GBA link | [docs/backlog.md](docs/backlog.md) Q3–Q8, Q10, Q11 |
| The Win32 Classic theme and the themes' tests and docs | [docs/themes-plan.md](docs/themes-plan.md) E11.5, E11.6 |
| Bundling Dolphin, its Wii input, states, cheats and Vulkan renderer | [docs/dolphin-plan.md](docs/dolphin-plan.md) |
| Switch games through Eden | [plan-eden.md](plan-eden.md) |

IDs, personas, sizing and the Definition of Done follow [plan.md §4](plan.md#4-conventions),
with `X<n>` for epics and `SX<n>.<m>` for stories. Several epics lift a v1.0 non-goal from
plan.md §1.2 (more systems, netplay); each one says so, and none of them should start before
v1.0 ships.

*Written 2026-12-26 against `shader-presets` at `afa34c6`.*

| Epic | Feature | Size | Order | Needs |
| --- | --- | --- | --- | --- |
| [X1](#x1--libretro-api-coverage) | libretro API coverage | M | 1 | — |
| [X2](#x2--disc-and-archive-detection) | Disc and archive detection (CHD, 7z) | S | 2 | — |
| [X3](#x3--sega-8--and-16-bit-systems) | Sega 8- and 16-bit systems | M | 3 | X2 for Sega CD |
| [X4](#x4--pc-engine--turbografx-16) | PC Engine / TurboGrafx-16 | S | 4 | X2 for CD games |
| [X5](#x5--more-handhelds-and-classics) | More handhelds and classics | M | 5 | X1 (rotation) |
| [X6](#x6--snes-add-ons) | SNES add-ons: Super Game Boy, Sufami Turbo, BS-X | M | 6 | X1 (subsystems) |
| [X7](#x7--network-foundation-and-core-downloads) | Network foundation and core downloads | M | 7 | M8 |
| [X8](#x8--arm-linux-flatpak-and-steam-deck) | ARM Linux, Flatpak and Steam Deck | M | 8 | M8, Q5 |
| [X9](#x9--saturn-and-dreamcast) | Saturn and Dreamcast | L | 9 | X2, M7 verified |
| [X10](#x10--arcade) | Arcade | M | 10 | X1 (rotation) |
| [X11](#x11--movies-and-recording) | Movies and recording | M | 11 | — |
| [X12](#x12--more-launched-emulators) | More launched emulators (PS2, 3DS, Eden on Windows) | M | 12 | M13 |
| [X13](#x13--vulkan-rendering) | Vulkan rendering | L | 13 | M12 |
| [X14](#x14--netplay) | Netplay | L | 14 | X7 |
| [X15](#x15--distribution-channels) | Distribution channels | S | with M8 | M8 |

---

## Wii U, what is left

Wii U games run through Cemu's core since 27 December 2026 ([README](README.md#wii-u-with-cemu)).
Left to do:

- [ ] Try real games: a `.wua`, a dumped folder and a `.wux` with its key. So far only a test
      program has run.
- [ ] Pin the core in `cores.lock.json` once libretro has a stable build of it, and bundle it
      with MoltenVK and libusb.
- [ ] Try it on Linux, where X13 verified Vulkan core readback. Windows x64 ran the Cemu homebrew probe through native
      OpenGL and kept presenting both colors after resizing.
      [Windows qualification](backlog-windows.md#windows-cemu-qualification)
      · [Vulkan work](#x13--vulkan-rendering)

## What every new system needs

X3, X4, X5, X9 and X10 add systems. Each system is done when all of this holds, so the epics
below list only what is particular to them.

- [ ] An entry in `src/systems/Systems.cpp` (`SystemId`, extensions, cores in preference
      order) and header detection where the extension is shared, with unit tests in
      `test_systems.cpp`, including inside `.zip` files.
- [ ] The default core is pinned in `cores.lock.json` with its license file, and its license
      is in the README's table. A non-commercial license (Genesis Plus GX, PicoDrive, FBNeo)
      is called out the way Snes9x's is.
- [ ] BIOS files are in the manifest with MD5 sums, so CONFIG → BIOS shows them.
- [ ] A default input profile, the system's button names in the INPUT window (golden image),
      and a section in `docs/input.md`.
- [ ] Cheats: a code recognizer in `CheatCodes`, CHEAT SEARCH regions from the core's memory
      map, and a case in `test_core_cheats.cpp`, or the "ISN'T AVAILABLE FOR THIS CORE"
      message where the core exposes no RAM.
- [ ] Savestates, rewind and battery saves are checked with a ROM that
      `tools/make-test-roms.py` generates; no commercial ROMs in the repo.
- [ ] The AppImage's smoke test boots that ROM in the bundled core.
- [ ] The README's system table and status line, and plan.md's vision line, name the system.

---

## X1 — libretro API coverage

`Session` answers about 40 environment calls today. The ones below are unhandled, and each
blocks a system or a feature in this backlog. This epic has no player-visible feature of its
own; it makes more cores work unmodified.

**SX1.1** As a player, I want games on rotated screens to appear upright.
- [x] `RETRO_ENVIRONMENT_SET_ROTATION` turns the picture; the viewport, aspect correction,
      filters, shader presets and snapshots follow. Tested with a `testcore` option that asks
      for each rotation. *Frames are turned as they arrive (in `Session`, and in `HwRenderer`
      for OpenGL cores), before the filters, so the scanline and CRT filters draw their lines
      across the upright picture. X10 covers lines that follow a vertical monitor.*

**SX1.2** As a player, I want to load games that need a second file.
- [x] `RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO` is recorded, and `Session` can start a game with
      `retro_load_game_special`. `testcore` gets a two-ROM subsystem to test it. *Each file's
      own save memory is kept too. Nothing in the GUI or on the command line starts a
      subsystem yet: that is X6.*

**SX1.3** As a developer, I want cores that ask for frontend services to get them.
- [x] `GET_VFS_INTERFACE` (v3), backed by `util/File`. *Not v4, so that Dolphin, which
      asks for v4, keeps its own file access.*
- [x] `SET_CONTENT_INFO_OVERRIDE` and `GET_GAME_INFO_EXT`, so a core can read a game from
      inside an archive without retroZ unpacking it to a temporary file.
- [x] `SET_FRAME_TIME_CALLBACK` and `SET_AUDIO_CALLBACK`, used by cores that pace themselves.
      *The sound is asked for after each frame, not from a sound thread, so runs repeat exactly.*
- [x] `SET_AUDIO_BUFFER_STATUS_CALLBACK` and `SET_MINIMUM_AUDIO_LATENCY` (up to 512 ms).
- [x] `GET_THROTTLE_STATE` and `GET_SAVESTATE_CONTEXT`, so cores know about fast-forward,
      rewind and (later) run-ahead and netplay states.
- [x] `SET_KEYBOARD_CALLBACK`, with a GAME FOCUS hotkey that sends the whole keyboard to the
      core and turns retroZ's own hotkeys off until it's pressed again. *Scroll Lock, in MISC
      KEYS. The core gets key events only while it is on.*
- [x] `GET_USERNAME` and `GET_LED_INTERFACE` (answered; no name is given, and LEDs are
      ignored).

**SX1.4** As a player, I want to blow into the microphone in DS games.
- [x] `GET_MICROPHONE_INTERFACE` through SDL3 audio capture, off until a core opens it. This
      closes the open microphone item in M10 (E10.2) and the one in the Dolphin plan. *The
      device is open only while the core listens and the game runs. Tested with SDL's file
      driver, not yet with a real microphone or a DS game.*
- [x] macOS gets the microphone usage description in `Info.plist`.

## X2 — Disc and archive detection

Disc systems share `.cue`, `.chd` and `.iso`. retroZ tells PlayStation, PSP, GameCube and Wii
ISOs apart by their headers, and since SX2.1 looks inside a `.chd` too. Every disc system added
later (Sega CD, PC Engine CD, Saturn, Dreamcast) needs its own check there.

**SX2.1** As a player, I want any disc image to open in the right system.
- [x] `Content` reads the first data track of a `.chd` (libchdr, in `third_party/` with its
      provenance) and of a `.cue`'s `.bin`, and passes it to the same header checks ISOs get.
- [x] The PSP `.chd` exception leaves the README and `docs/ppsspp.md`.
- [x] An image no check recognizes opens a ZSNES-style list of the disc systems to choose
      from, and the choice is remembered for that file.
- [x] The CHD reader is fuzzed alongside the patch parsers. *Checked with small discs packed
      by independent encoders in eight of version 5's nine codecs (not Huffman), not yet with a
      `.chd` made by chdman. Files older than version 5 (2012) go to the list.*

**SX2.2** As a player, I want `.7z` files to load like `.zip` files do.
- [x] `.7z` archives open in LOAD GAME and from the command line (LZMA SDK, public domain).
      Solid archives are unpacked once, to memory, up to a size limit; above it a message
      says to extract the file. *The limit is 1 GB for a block of files packed together. LZMA,
      LZMA2 and uncompressed archives open; one with a password, or packed with PPMd, BZip2 or
      Deflate, gets a message too. As in a `.zip`, a `.cue` can't find its `.bin` in there.*
- [x] Soft-patches inside or next to a `.7z` work as they do for `.zip`.
- [x] The archive reader is fuzzed. This also covers plan.md's S9.2.1 for archives. *It found
      two ways a damaged `.zip` could go wrong: retroZ could freeze while opening it, or load a
      game made of whatever was in memory.*

## X3 — Sega 8- and 16-bit systems

Lifts the "systems beyond the seven listed" non-goal. Genesis / Mega Drive, Master System,
Game Gear and Sega CD through Genesis Plus GX; 32X through PicoDrive.

**SX3.1** As a player, I want my Sega games in the same blue GUI.
- [x] Five systems registered: `.md` `.gen` `.smd` (and `.bin`), `.sms`, `.gg`, `.32x`, and
      Sega CD discs.
- [x] `.bin` is ambiguous with bare PlayStation images. A Genesis ROM is recognized by `SEGA`
      at `0x100`; a Master System or Game Gear ROM by `TMR SEGA` at `0x7FF0`; a Sega CD disc
      by `SEGADISCSYSTEM` in its first sector. Cues, CHDs and playlists use the same disc check.
- [x] Sega CD BIOS files (`bios_CD_U.bin`, `bios_CD_E.bin`, `bios_CD_J.bin`) in the manifest;
      a missing one shows the same message a missing PlayStation BIOS does.
- [x] Three- and six-button pads: the INPUT window shows A B C X Y Z START MODE, and the pad
      type is a per-game setting (some games misbehave with six buttons).
- [x] Cheat recognizers for Genesis Game Genie (`XXXX-XXXX`) and Pro Action Replay, and
      Master System / Game Gear Game Genie and Pro Action Replay.
- [x] Game Gear uses the handheld window sizing. The shader browser opens to the Starter
      Pack's handheld folder on its first visit, with the LCD grid preset ready to select.

Both default cores and their non-commercial licenses are pinned. The generated Sega tests
exercise cheats, savestates, rewind and battery saves on all five systems. Sega CD uses an
original test boot ROM with the generated disc. The AppImage smoke script runs all five
systems with the bundled cores.

## X4 — PC Engine / TurboGrafx-16

**SX4.1** As a player, I want to play HuCards and CD games.
- [x] `.pce` and `.sgx` through Beetle PCE (or Beetle PCE Fast where speed matters; decide by
      measuring on the reference machine).
- [x] CD games need `syscard3.pce` in the BIOS folder. PC Engine CD discs have no reliable
      header, so they are the fallback when SX2.1 finds a data track no other check claims,
      and they appear in its chooser.
- [x] Two- and six-button pads, and the five-player multitap on retroZ's five players.

On an M1 Max, the median of three 1,800-frame headless runs was 1.61 ms of CPU time per
HuCard frame in Beetle PCE, 0.26 ms in Beetle PCE Fast, and 2.77 ms per SuperGrafx frame
in Beetle PCE. Beetle PCE supports both cartridge formats within the 16.7 ms frame
budget and is the bundled default.

The generated fixtures check SuperGrafx's distinct work RAM, CUE, CHD and single-track ISO
loading, both pad modes across five ports, savestates and battery RAM. They use an original test
boot ROM for CD tests. The Linux package pins Beetle PCE at `9a301c0`.

## X5 — More handhelds and classics

Small systems that mostly need a registry entry each, grouped so the shared work (rotation,
odd aspect ratios) is done once.

**SX5.1** As a player, I want the small systems too.
- [x] Neo Geo Pocket and Color (`.ngp` `.ngc`, Beetle NeoPop).
- [x] WonderSwan and Color (`.ws` `.wsc`, Beetle Cygne). Games that are played sideways turn
      the picture and the controls together (SX1.1).
- [x] Virtual Boy (`.vb`, Beetle VB), with the core's red/black and anaglyph modes left in
      CORE OPTS.
- [x] Atari 2600 (`.a26`, Stella), Atari 7800 (`.a78`, ProSystem) and Atari Lynx (`.lnx`,
      Handy, which also rotates).
- [x] The handhelds here join `System::handheld()`.

The generated fixtures exercise each core's RAM, savestates and rewind. WonderSwan and Virtual
Boy battery saves are verified across reloads. WonderSwan starts in the orientation specified
by the cartridge and uses the core's matching direction map. Handy rotates its picture and pad
together and boots homebrew with its built-in boot behavior. Original Atari BIOS dumps are
optional and were not used in the fixture tests.

## X6 — SNES add-ons

ZSNES ran Sufami Turbo and BS-X games, and the `.st` and `.bs` extensions are already
registered. Snes9x and bsnes load them, and Super Game Boy games, as libretro subsystems.

**SX6.1** As a player, I want to play Sufami Turbo, BS-X and Super Game Boy games.
- [x] Sufami Turbo: opening a `.st` game loads it with the Sufami Turbo BIOS (`STBIOS.bin`)
      through SX1.2. A second cartridge can be chosen from GAME → LOAD, as on the hardware.
- [x] BS-X: a `.bs` game loads with the BS-X BIOS when it needs one.
- [x] Super Game Boy: a `.gb` game can be opened in the SNES core with the SGB BIOS, for
      borders and SGB palettes. Offered as a per-game setting (Q4), off by default so `.gb`
      still boots instantly in Gambatte.
- [x] The three BIOS files are in CONFIG → BIOS. Saves for each cartridge go where that game's
      saves would go if it were loaded alone.
- [x] Check in `divergences.md` how ZSNES 1.51 presented each of these and match it.

The Sufami fixture checks that both slots see their cartridges and that moving a game
between slots keeps its own save. The Satellaview tests run a stand-alone cartridge and
one that uses the boot ROM. The Super Game Boy fixture verifies the border option,
forwards the Game Boy save path to bsnes and checks that NO SAVE SRAM preserves the
file. The fixtures use original test programs and boot images.

## X7 — Network foundation and core downloads

The HTTPS client is shared infrastructure for the cheat
database download (SQ1.7), RetroAchievements (Q8), netplay (X14) and core downloads.

**SX7.1** As a developer, I want one audited way to make HTTPS requests.
- [x] An HTTPS client in `platform/` using each OS's TLS (WinHTTP, NSURLSession) and libcurl
      on Linux, so no TLS library is bundled. Requests run off the main thread and can be
      cancelled.
- [x] Nothing is fetched unless the player starts it. A single "ALLOW NETWORK ACCESS" setting,
      off by default, gates every caller; documented in `docs/config.md`.
- [x] Unit tests run against a local server; CI needs no outside network.

**SX7.2** As a player, I want to install and update cores from inside retroZ.
- [x] CONFIG gets a CORES window in ZSNES's style: each system, the core found for it, its
      version and license, and INSTALL or UPDATE.
- [x] Downloads come from the libretro buildbot, pinned by SHA-256 in a signed core list that
      ships with each retroZ release (an extension of `cores.lock.json` to Windows and macOS).
      A file whose hash doesn't match is deleted and never loaded.
- [x] The core's license is shown before a non-commercial or GPLv3 core is installed, and
      saved beside it.
- [x] On macOS, downloaded cores need the `disable-library-validation` entitlement. This
      settles plan.md's open question 3; record the decision there.
- [x] Release builds can then ship small (no bundled cores) or full.

The macOS and Linux loopback tests cover consent, certificate rejection, timeouts and
cancellation. The signed-list tests reject a changed manifest, archive, library and license.
The macOS build installed Gambatte from the signed list over real HTTPS. WinHTTP and
Windows signature verification cross-compiled. Native Windows execution and the Windows
ZIP build still need verification on Windows.

Apple Silicon buildbot archives come from the rolling feed. A package accepts the exact
archives it signed, so a changed nightly requires a newer retroZ package. The Windows and
Linux x86-64 lists reference fixed stable archives.

## X8 — ARM Linux, Flatpak and Steam Deck

**SX8.1** As a player with an ARM Linux machine, I want a download for it.
- [x] An aarch64 AppImage built in CI on an ARM runner, with an aarch64 entry in
      `cores.lock.json` (or cores built from pinned source, S8.1.2, where the buildbot has
      none).
- [ ] Runs on Raspberry Pi 5 (OpenGL ES fallback if desktop GL 3.3 isn't there; decide after
      measuring) and on Asahi Linux.
- [x] N64 and DS dynarecs are checked on arm64.

**SX8.2** As a Steam Deck player, I want retroZ in Game Mode.
- [ ] A Flatpak manifest (plan.md S8.4.1's stretch goal) with the cores as an extension, built
      and tested in CI.
- [ ] Under gamescope: fullscreen at 1280×800 with integer scaling by default, the Steam
      overlay and on-screen keyboard work, and suspend and resume don't break audio.
- [ ] With Q5 done, a first launch needs no keyboard or mouse from boot to a saved state.
- [x] A controller layout and artwork for adding retroZ as a non-Steam game.

Linux ARM64 uses hash-pinned source archives for every bundled core and their build
dependencies. The native ARM64 tests ran 120 frames each through Mupen64Plus-Next's
dynamic recompiler and a JIT-enabled melonDS DS build. The ARM AppImage job builds
on Ubuntu 22.04 and runs an AppImage smoke test on an ARM runner. A local build in
the same Ubuntu 22.04 ARM64 environment passed CTest, the bundled-core checks and
the AppImage game and GUI smoke suite. The hosted job still needs its first run.

The Flatpak workflow builds separate application and core bundles and checks that a
ROM uses a core from the mounted extension. Game Mode was verified fullscreen with integer
scaling at 1280×800 under Xvfb and Openbox. See the
[Steam Deck layout and artwork](packaging/steam-deck/README.md) for the shortcut setup.
A local native ARM64 Flatpak 1.18.6 build composed the AppStream metadata, exported
and installed both bundles from the Freedesktop 25.08 SDK, and ran the original SNES
fixture for 120 frames through the mounted Snes9x extension. The installed app also
passed the 1280×800 Game Mode smoke test under Xvfb and Openbox. The hosted Flatpak job
still needs its first run.
Raspberry Pi 5 desktop GL availability, Asahi Linux, and the Steam overlay, keyboard and
audio resume need device testing. The clean-profile Deck run also depends on Q5.

## X9 — Saturn and Dreamcast

Both are hardware-rendered or heavy cores, so this waits until PlayStation and N64 are
verified with real cores (M7).

**SX9.1** As a player, I want to play Saturn games.
- [x] Beetle Saturn as the default, with Kronos as the OpenGL alternative on Linux and
      Windows. See [the performance measurements](docs/perf.md).
- [x] Discs are recognized by `SEGA SEGASATURN` in the first sector (SX2.1).
- [x] BIOS files in the manifest; multi-disc games use the existing GAME → DISC window.
- [x] The 3D Control Pad's analog stick and triggers use retroZ's analog settings.
- [x] The internal backup RAM and the backup cartridge are kept per game.

**SX9.2** As a player, I want to play Dreamcast games.
- [x] Flycast (GPL-2.0) through the existing OpenGL context; `.gdi`, `.cdi` and `.chd`,
      recognized by `SEGA SEGAKATANA`.
- [x] `dc_boot.bin` and `dc_flash.bin` are optional (Flycast has a replacement BIOS), shown
      in CONFIG → BIOS like the DS files.
- [x] VMU saves per game; the VMU screen is left to the core's own on-screen display.
- [x] Analog triggers and rumble. Arcade boards (Naomi, Atomiswave) stay out; see X10.
- [x] States are large, as Dolphin's are; they use the compression planned in the Dolphin
      plan.

The X9 prerequisite was checked with original PlayStation and Nintendo 64 programs in
SwanStation and Mupen64Plus-Next on Linux ARM64 with OpenGL. Beetle Saturn and Kronos
ran the original two-disc playlist on Linux, and the macOS Beetle test swapped discs and
verified both backup files. Both Saturn cores build on ARM64. Flycast booted the original
GDI on Linux x86-64 and ARM64, and also booted its CHD conversion through the ARM64 app.
The ARM64 app wrote a per-game VMU, saved a compressed state, and loaded it on the next
launch. Real `.cdi` media, physical controller rumble and native Windows runs remain to
be checked.

## X10 — Arcade

**SX10.1** As a player, I want to play arcade games.
- [x] FinalBurn Neo as the core. Arcade games are `.zip` romsets named by the core, so they
      can't be sniffed: a `.zip` is an arcade game when it holds no file another system
      claims and its name is in the core's game list (a text list generated from the pinned
      core at build time).
- [x] The zip goes to the core unopened, as it already does for cores that take archives.
- [x] A missing parent set or BIOS set (`neogeo.zip`) is reported by name from the core's log
      message instead of a bare "COULD NOT LOAD".
- [x] Vertical games turn the picture (SX1.1), with a setting to open them in a portrait
      window.
- [x] Scanline filters and CRT presets run down the picture in vertical games, as on the
      cabinet's turned monitor, which means turning the picture after the filters.
- [x] Service and test buttons, coin and start are bindable; DIP switches appear in CORE OPTS.
- [x] FBNeo's license is non-commercial; treat it as Snes9x's is.
- [x] MAME is out of scope: its romsets change with every version, which doesn't fit "open a
      file and play".

Verified with original placeholder ZIPs on macOS and native Linux ARM64. FinalBurn Neo reported `puckman.zip`
as the missing parent and `neogeo.zip` as the missing BIOS. The OpenGL test checks
the scanline output at every rotation. The pinned ARM64 core built successfully and
the DAT generated 8,034 arcade names. A complete player-owned set for gameplay,
DIP and service button testing, and a physical portrait display remain to be checked.

## X11 — Movies and recording

ZSNES recorded input movies (`.zmv`) and dumped video. retroZ implements both through
**MISC → MOVIE OPT**.

**SX11.1** As a player, I want to record my play and watch it back.
- [x] MOVIE OPT opens ZSNES's movie window: RECORD, PLAY, STOP, the slot numbers and the
      "start from" choices (power-on, reset, now). Golden image against ZSNES's.
- [x] A movie stores the core's name and version, the game's checksum, the starting state
      and each frame's input for every player. Playback refuses a different game and warns
      on a different core version.
- [x] retroZ uses its own container. Reading real `.zmv` files is not a goal: they depend on
      ZSNES's own emulation timing.
- [x] The 600-frame test records and replays `testcore` and 22 original game fixtures
      across 15 bundled cores, and compares final frame hashes.
- [x] ZSNES's chapter hotkeys and movie messages use the wording from its source.
- [x] The MOVIE OPT placeholder leaves `divergences.md`.

**SX11.2** As a player, I want a video file of my play.
- [x] DUMP in the movie window writes the game's native frames and audio to a file, from live
      play or from a movie, at exact speed even when the machine is slower.
- [x] retroZ writes lossless AVI with its existing PNG encoder and stereo PCM audio.
- [x] The dump can include the video filter or shader preset.

The test core also verifies replayed controller values, audio samples and chapter seeks.
The macOS and native Linux ARM64 tests passed with all 22 game fixtures. A 600-frame AVI checked with `ffprobe`
contained 600 lossless 256×224 frames at 60 Hz and 320,400 stereo samples at 32,040 Hz,
for 10 seconds. FinalBurn Neo movie playback still needs a complete player-owned set.

## X12 — More launched emulators

Eden runs outside retroZ through `src/platform/ExternalLauncher.cpp`.
Other systems have no usable libretro core but a good standalone emulator, and can use the
same seam.

**SX12.1** As a developer, I want the Eden launcher to be a general one.
- [x] `platform/Eden` becomes a table-driven external launcher: for each emulator, how to
      find it, its arguments, its file types and its install message. Eden's tests keep
      passing against the new code with the fake executable.

**SX12.2** As a player, I want PlayStation 2 and 3DS games to open from LOAD GAME.
- [x] PS2 discs are recognized by `BOOT2` in `SYSTEM.CNF`, including when the config is beyond
      the initial header read. Prefer an installed, loadable LRPS2 or ARMSX2 core, with
      PCSX2 as the fallback. Prefer the maintained Azahar core for 3DS, with standalone
      Azahar as the fallback. [LRPS2](https://docs.libretro.com/library/lrps2/) ·
      [ARMSX2](https://docs.libretro.com/library/armsx2/) · [Azahar](https://docs.libretro.com/library/azahar/)
- [x] Each is found if installed (PATH, Flatpak, the usual app folders); retroZ installs
      nothing and touches none of their data.
- [x] retroZ's game keeps its state while the other emulator runs, as with Eden.

**SX12.3** As a player on Windows, I want Switch games to launch too.
- [x] `tools/install-eden.py` installs the pinned Windows x64 release. RetroZ
      finds the default install or uses a configured path and boots the
      smoke test's homebrew NRO.
      [Windows qualification](backlog-windows.md#windows-eden-qualification)

Azahar 2127.1.1 ran the original `loop.3dsx` for 120 frames through Vulkan on Apple Silicon.
The macOS fake-emulator tests checked argument passing, pause, resume and process lifetime
for all three standalone emulators. The published macOS ARMSX2 nightly links to libraries
at build-machine paths, so the launcher skips that unloadable build. Booting a PS2 game in
LRPS2 or ARMSX2 still needs a usable core build and a player-provided BIOS. The Eden 0.2.1
ZIP's checksum, executable and licenses were verified.

## X13 — Vulkan rendering

plan.md §6 and risk 1 (macOS dropping OpenGL) both point here, and the Dolphin plan has the
first stories for `RETRO_HW_CONTEXT_VULKAN`. This epic is what remains after Dolphin's.

Windows x64 can share Vulkan core frames with its OpenGL frontend through Direct3D 11.
[Windows Vulkan qualification](backlog-windows.md#windows-vulkan-qualification)

**SX13.1** As a player, I want accurate N64 graphics and a future-proof macOS build.
- [x] retroZ's own presenter, filters and GUI compositing can run on Vulkan (MoltenVK on
      macOS), chosen at startup, with OpenGL kept as the fallback.
- [x] ParaLLEl-RDP for the N64 in Mupen64Plus-Next, offered as a CORE OPTS choice.
- [x] librashader's Vulkan runtime for shader presets, so `.slangp` presets work on both.
- [x] The golden images and the Mesa GL tests gain a Vulkan run on lavapipe in CI.
- [x] `docs/hw-render.md` describes both paths.

Apple Silicon passed 17 CTest tests with MoltenVK and the pinned OpenGL/Vulkan
librashader runtime. Native Linux ARM64 passed the OpenGL and Vulkan suites on Mesa
llvmpipe/lavapipe, including the existing GUI and library golden images. Both platforms
ran the original N64 program for 120 frames through ParaLLEl-RDP and produced
`d57113ba479e9a5f`. The Linux run used the ARM64 core built from the pinned source.
When MoltenVK was unavailable, the macOS app switched to OpenGL and completed a
15-frame window smoke test. Native Windows Vulkan and physical GPU performance
still need device testing.

## X14 — Netplay

Lifts the netplay non-goal. NETPLAY → INTERNET opens the connection window from the
classic menus.

**SX14.1** As a developer, I want to know which netplay design fits before building it.
- [x] A spike compares speaking RetroArch's netplay protocol (so retroZ players can join
      RetroArch hosts) with a small rollback protocol of retroZ's own. Record the result here.
- [ ] Measure savestate size and save/load time for each bundled 2D core: rollback needs
      states well under a frame's time. Cores that fail get "NETPLAY ISN'T AVAILABLE FOR
      THIS CORE."

**SX14.2** As a player, I want to play a two-player game with a friend online.
- [x] The INTERNET window in ZSNES's style: HOST, JOIN, an address field and a status line.
      Direct connections first; a relay or lobby is a later story.
- [x] Both sides must have the same game (checksum) and core version; a mismatch says which.
- [x] Input delay is adjustable; rollback hides the rest. Savestate loading, rewind, cheats
      and slow motion are off during a session, with messages.
- [x] A loopback test in CI runs two sessions of `testcore` for 600 frames with injected
      latency and loss, and compares their frame hashes.

[Netplay design and state timings](docs/netplay.md) records the choice of a direct UDP
protocol and the 22 measured fixtures. The FinalBurn Neo measurement still requires a
complete player-owned set. macOS and native ARM64 Linux each ran two sessions for
600 frames with packet loss and variable delay and matched the reference frame hash
`fe160c702036aea5`. The menu controls also passed a GUI test. Neither side advanced
when the game checksums differed. A
two-machine Internet session and native Windows networking still need field testing.

## X15 — Distribution channels

**SX15.1** As a player, I want to install retroZ the way I install everything else.
- [x] The tagged release workflow generates Flathub, AUR, Homebrew and winget submissions
      from verified release assets and produces a signed checksum list.
- [x] [Packaging](docs/packaging.md#distribution-channels) records each maintenance handoff
      and the signing configuration for the first tagged release.
- [ ] Configure the release signing credentials and publish a signed tag. Set up the
      maintainers' accounts and submit the generated manifests to the four registries.
- [ ] Review GPLv3 and other core redistribution terms before any future bundled-core
      submission. The tagged and registry packages are core-free under plan.md §8.

The generated core-free Flatpak built from the source archive, installed on ARM64
and opened the GUI for 60 frames. Arch's `makepkg` generated `.SRCINFO`, verified
the source checksum, built the x86-64 package and ran its installed executable.
The ARM64 AppImage passed its GUI smoke test. The x86-64 AppImage's extracted payload
passed the same GUI check under translation. The locally signed Mac archive passed
its GUI smoke test and the Homebrew cask passed Ruby syntax checks.

A disposable OpenPGP key signed and verified the checksum list. The generator
rejected a tampered checksum before writing any submissions. All three winget
documents passed Microsoft's schemas using a placeholder Windows ZIP. Native
Windows installation, production signing, notarization and registry acceptance
depend on the release owner and registry maintainers.

---

## Not planned

Ideas that came up and were left out, with the reason, so they aren't proposed again without
new information.

| Idea | Why not |
| --- | --- |
| Cloud save sync | Needs accounts and a service to run. Saves are plain files in one folder, which any sync tool handles. |
| Mobile, console and web ports | The GUI is built around a mouse pointer and a keyboard, and the cores' JITs aren't allowed on iOS. |
| MAME | See X10: romsets tied to core versions. |
| Home computers (DOS, Commodore 64, Amiga) | They need disk management, a full keyboard and per-game setup, which is a different program from "open a ROM and play". SX1.3's keyboard callback leaves the door open. |
| Translations of the GUI | ZSNES's 5×5 font has no glyphs beyond ASCII. Possible for the raster themes only (they draw IBM Plex Sans); revisit if a theme becomes the default. |
