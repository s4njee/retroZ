# Quality-of-Life Backlog

Features that make retroZ nicer to play with, beyond the ZSNES port in `plan.md`. Items are
unscheduled; the order below is the suggested order of work. IDs, personas, sizing and the
Definition of Done follow `plan.md` §4, with `Q<n>` for epics and `SQ<n>.<m>` for stories.

| Epic | Feature | Size | Priority |
| --- | --- | --- | --- |
| [Q1](#q1--cheats-that-work-on-every-system) | Cheats that work on every system | L | **1** |
| [Q2](#q2--soft-patching-ipsupsbps) | Soft-patching (IPS/UPS/BPS) | S | 2 |
| [Q3](#q3--save-safety) | Save safety: backups and undo | S | 3 |
| [Q4](#q4--per-game-and-per-system-settings) | Per-game and per-system settings | M | 4 |
| [Q5](#q5--controller-only-play) | Controller-only play | S | 5 |
| [Q6](#q6--run-ahead) | Run-ahead (lower input latency) | M | 6 |
| [Q7](#q7--game-list-conveniences) | Game-list conveniences | S | 7 |
| [Q8](#q8--retroachievements) | RetroAchievements | L | 8 |
| [Q9](#q9--retroarch-shader-presets) | RetroArch shader presets (`.slangp`) | L | 9 |
| [Q10](#q10--real-wii-remotes) | Real Wii Remotes (after Dolphin, M12) | M | 10 |
| [Q11](#q11--game-boy-advance-link-for-the-gamecube) | Game Boy Advance link for the GameCube (after Dolphin, M12) | M | 11 |

---

## Q1 — Cheats that work on every system

**Goal:** a player can enter the usual codes for every system retroZ runs (Game Genie, Pro
Action Replay, GameShark, Action Replay, CodeBreaker), find their own with CHEAT SEARCH, and
get the same behaviour on SNES, NES, Game Boy/Color, GBA, PlayStation and N64.

**Status (2026-12-01):** SQ1.1, SQ1.2 and SQ1.4 are done, SQ1.3 is done apart from the
PlayStation and N64 run-through (all four 2D cores pass in the packaging build), and SQ1.5 is
done apart from storing found cheats as codes. The user guide is [cheats.md](cheats.md). The
findings below are what the work started from.

### Where we started

retroZ has two cheat paths (`src/emu/Cheats.h`):

1. **Codes** typed in CHEAT → ADD CODE go to the core through `retro_cheat_reset` and
   `retro_cheat_set` (`Session::applyCheats`), one call per enabled code.
2. **RAM cheats** from CHEAT SEARCH are written by retroZ into `RETRO_MEMORY_SYSTEM_RAM`
   before every frame, as ZSNES did.

The codes path is SNES-shaped: the code field takes 14 characters, the list shows 12, and the
help text says "GAME GENIE, PAR, AND GF". The RAM path only knows SNES addresses
(`displayAddress`) and only shows a code equivalent for SNES.

What each bundled core does, from its libretro source (current upstream; the bundled 1.22.2
builds may differ in detail, which SQ1.3 checks):

| System | Core | Codes `retro_cheat_set` accepts | Several codes in one entry | `RETRO_MEMORY_SYSTEM_RAM` | Gaps for retroZ |
| --- | --- | --- | --- | --- | --- |
| SNES | snes9x | Game Genie (`XXXX-XXXX`), PAR (`AAAAAAVV`), GoldFinger removed; `AAAAAA:VV` converted to PAR | Yes: split on `+ , . ;` and space | 128 KB WRAM | Help text still promises GF codes |
| NES | mesen | Game Genie (6 or 8 letters), Pro Action Rocky (8 hex), `AAAA:VV`, `AAAA?CC:VV` | **No**: one code per call; anything else is silently ignored | 2 KB internal RAM (cartridge WRAM only through memory maps) | `+`-joined codes from RetroArch `.cht` files do nothing |
| GB / GBC | gambatte | Game Genie (with `-`), GameShark (`01VVAAAA`) | Yes: `+` becomes `;` | WRAM | — |
| GBA | mgba | GameShark / Action Replay (`XXXXXXXX YYYYYYYY`), CodeBreaker (`XXXXXXXX YYYY`) | Yes: space or `+` | **None** (only memory maps) | Codes longer than 14 characters can't be typed; **CHEAT SEARCH has no RAM** |
| PlayStation | swanstation | GameShark pairs (`80AAAAAA VVVV`, `30AAAAAA 00VV`, …) | Yes: any separator between pairs | 2 MB main RAM | Multi-line codes don't fit the field |
| N64 | mupen64plus_next | GameShark pairs (`80AAAAAA 00VV`, `81AAAAAA VVVV`, `D0…` activators) | Yes: any non-hex separator | 8 MB RDRAM, **stored as native 32-bit words** | Multi-byte searches read the wrong bytes and addresses don't match GameShark codes |

None of the cores report whether a code was understood: a typo just does nothing.

**Approach.** Keep handing codes to the cores, which know their systems' encodings and can
patch ROM reads (Game Genie) that retroZ can't do from outside. Add a thin retroZ layer that
checks and normalizes each code per system before the core sees it, and make retroZ's own
RAM engine work on every system by reading the cores' memory maps. That way every code type
works, and searching and freezing RAM behaves the same everywhere.

### SQ1.1 Code entry fits every system (S)

As a player, I want to type the codes of the system I'm playing, however long they are.
- [x] ADD CODE's code field takes up to 64 characters and scrolls horizontally while typing,
      in ZSNES's field style; spaces are allowed in codes.
- [x] The help text under the fields names the formats for the running system (e.g. "VALID
      CODES: GAMESHARK, ACTION REPLAY, CODEBREAKER" for GBA). SNES drops "GF". Golden images
      for each system's variant.
- [x] The list shows long codes shortened with a marker, and the full code of the selected
      cheat in a status line, so nothing is hidden.
- [x] Codes joined with `+` (RetroArch `.cht` style) work on every core: retroZ splits them for
      cores that take one code per call (Mesen) and passes them through otherwise.

### SQ1.2 Codes are checked before they are added (M)

As a player, I want to know when I mistype a code instead of it silently doing nothing.
- [x] A per-system recognizer in `emu/` (no core needed) identifies each part of a code: SNES
      Game Genie or PAR; NES Game Genie, PAR or `AAAA:VV`; GB Game Genie or GameShark; GBA
      GameShark/AR (8+8) or CodeBreaker (8+4); PSX and N64 GameShark pairs. Unit tests cover
      every format with valid and invalid examples.
- [x] An unrecognized code isn't added; the message line says "INVALID CODE" (ZSNES message
      style). A recognized code is normalized (case, separators) before it's stored.
- [x] The list's description defaults to the code type ("GAME GENIE", "GAMESHARK", …) when
      the player leaves it empty.
- [x] Codes loaded from `.cht` files are checked too; unrecognized ones load disabled.
      *They're named in the log; there's no on-screen count yet.*

### SQ1.3 Every core is verified, in CI where possible (M)

As a developer, I want a test that fails if cheats stop working on any bundled core.
- [x] A cheat test ROM per 2D system: each frame it copies a fixed ROM byte and some RAM bytes
      to other RAM addresses, so the test sees what the game reads. *Written by the test itself
      (`tests/unit/test_core_cheats.cpp`) rather than `tools/make-test-roms.py`.*
- [x] A test (run in the Package workflow, where the bundled cores exist) loads each ROM in
      its bundled core and checks through `RETRO_MEMORY_SYSTEM_RAM` (or the memory map) that:
      a RAM-write code (PAR/GameShark/CodeBreaker) sets its address; a Game Genie ROM patch
      changes the copied byte (SNES, NES, GB); disabling the cheat restores the original
      values; and a `+`-joined code applies both parts.
- [x] The same test checks retroZ's own RAM cheats on every system.
- [x] PlayStation and N64 need a BIOS or boot code that can't be generated, so they get a
      written manual checklist (one known GameShark code per system in a real game, plus
      CHEAT SEARCH) in `docs/cheats.md`, run before each release.
- [x] Cheats still apply after GAME → RESET and after loading a savestate (checked on the 2D
      cores). *After a disc swap (PSX) is on the manual checklist.*

### SQ1.4 CHEAT SEARCH and RAM cheats on every system (M)

As a player, I want CHEAT SEARCH to find values in any game, not just SNES ones.
- [x] `Session` handles `RETRO_ENVIRONMENT_SET_MEMORY_MAPS` and keeps the descriptors;
      `Session` exposes the system's searchable RAM as a list of regions with their bus
      addresses (from the map) or `RETRO_MEMORY_SYSTEM_RAM` when a core gives no map.
- [x] Per system, the searched regions are: SNES WRAM; NES internal RAM and cartridge WRAM
      (`$6000`); GB/GBC WRAM and HRAM; GBA EWRAM and IWRAM; PSX main RAM; N64 RDRAM.
- [x] N64 RDRAM is read and written with mupen's word layout (byte address XOR 3 on
      little-endian hosts), so 1-, 2-, 3- and 4-byte searches see the game's big-endian values
      and RAM cheats write the right bytes. Multi-byte values are big-endian on N64 and
      little-endian elsewhere.
- [x] Searching 8 MB (N64) stays responsive: each search step takes under 100 ms on CI
      hardware (unit benchmark). *About 17 ms per step in a Release build.*
- [x] When a core exposes no RAM, CHEAT → SEARCH says "CHEAT SEARCH ISN'T AVAILABLE FOR THIS
      CORE." instead of opening an empty search.

### SQ1.5 System addresses and shareable codes (S)

As a player, I want found cheats shown the way that system's codes are written, so I can share
them or look them up.
- [x] Addresses show as the system's bus addresses: `7E0000` SNES, `0000`/`6000` NES,
      `C000` GB, `02000000`/`03000000` GBA, `80000000` PSX and N64.
- [x] CHEAT SEARCH's "PAR CODE EQUIVALENT" becomes "CODE EQUIVALENT" with the system's usual
      RAM-write code: PAR (SNES), `AAAA:VV` (NES), GameShark (GB, PSX, N64), CodeBreaker (GBA).
- [ ] ADD TO LIST can store the cheat as that code instead of a RAM cheat, so it's saved in a
      form RetroArch and other emulators understand. RAM cheats already in `.cht` files keep
      loading.

### SQ1.6 Cheat search conveniences (S)

As a player, I want to recover from a wrong search step and watch values change.
- [ ] UNDO steps back one search (keeps up to 8 previous candidate sets).
- [ ] The result list shows each candidate's current value, updated while the GUI is open.
- [ ] A result can be set to a new value once ("POKE") as well as frozen (ADD TO LIST).

### SQ1.7 Cheat database (M)

As a player, I want to pick known cheats for my game instead of typing them.
- [ ] CONFIG → PATHS gets a CHEATS DATABASE folder; it defaults to RetroArch's cheats folder
      when one exists, and works with a checkout of `libretro-database`'s `cht/` tree.
- [ ] CHEAT → BROWSE gets a DATABASE button that lists the `.cht` files matching the game's
      system and name (No-Intro/Redump names, ignoring region and revision tags), and imports
      the chosen file's cheats disabled.
- [ ] Imported codes go through SQ1.2's checks.
- [ ] Downloading the database from inside retroZ is a separate, later story (it needs an HTTP
      client and a licence check of the database before anything is fetched or bundled).

### SQ1.8 Cheat hotkeys (S)

As a player, I want to switch cheats without opening the GUI.
- [ ] New MISC KEYS bindings, unbound by default: CHEATS ON/OFF (all), NEXT CHEAT, PREVIOUS
      CHEAT and TOGGLE CHEAT, with ZSNES-style messages such as "CHEAT 3 ON: INFINITE LIVES".
- [ ] Listed in `docs/zsnes-reference/hotkeys.md` and `docs/config.md`.

**Exit criteria for Q1:** SQ1.3's tests pass on all four 2D systems in CI, the PSX and N64
checklist passes, and `docs/cheats.md` documents the formats per system and the remaining
divergences from ZSNES.

---

## Q2 — Soft-patching (IPS/UPS/BPS)

**SQ2.1** As a player, I want translation and hack patches applied automatically.
- [x] "ENABLE IPS AUTO-PATCHING" in CONFIG → OPTIONS (greyed out until Q2) works: a `.ips`,
      `.ups` or `.bps` next to the game with the same name is applied in memory at load; the
      file on disk is never changed.
- [x] UPS and BPS checksums are verified; a mismatch shows a message and loads the unpatched
      game. *A message also confirms a patch that was applied. A UPS or BPS patch made for a
      SNES ROM without a copier header still applies to a dump that has one.*
- [x] Works inside `.zip` files, and for cores that load from a path (the patched image goes
      to a temporary file). Not offered for disc images. *The patch can be next to the zip
      (named after it or the game inside) or inside it. A core that takes `.zip` files itself
      gets the zip unpatched.*
- [x] Fuzz test on the three patch parsers. *`fuzz/patch_fuzzer.cpp` (libFuzzer, built by the
      `linux-asan` preset) repairs UPS and BPS checksums so the parsing behind them gets
      exercised; CI runs it for 60 s in the ASan job, and a 10-minute local run (659,319
      patches) found nothing. A deterministic 3,000-patch version runs with the unit tests.*

## Q3 — Save safety

**SQ3.1** As a player, I want to recover from overwriting the wrong state or a corrupted save.
- [ ] UNDO SAVE STATE and UNDO LOAD STATE hotkeys (unbound by default) restore the slot or
      the game as it was before the last save or load.
- [ ] Battery saves keep the last 3 versions (`<game>.srm.1`–`.3`), rotated once per session
      when the save first changes.
- [ ] Settings for both in CONFIG → SAVES; documented in `docs/config.md`.

## Q4 — Per-game and per-system settings

**SQ4.1** As a player, I want a filter, aspect and core options that stick to one game or one
system.
- [ ] Video filter, display mode, aspect correction, core options and emulation speed can be
      saved for the current game or the current system. Per-game input bindings already exist
      and use the same storage.
- [ ] Order: game overrides system overrides global. The windows show which level a value
      comes from.
- [ ] Overrides are small INI files under `config/` in the data folder.

## Q5 — Controller-only play

**SQ5.1** As a player on a couch or a Steam Deck, I want to do everything without a keyboard.
- [ ] Pad shortcuts work out of the box: the hotkey enable button (today only
      `enable_button` in `retroz.cfg`, unset by default) defaults to Back/Select, with default
      bindings for opening the GUI, saving and loading states and fast-forward.
- [ ] The enable button and pad shortcuts can be set in MISC → MISC KEYS.
- [ ] Text fields (cheat descriptions, codes) get an on-screen keyboard in ZSNES's style.

## Q6 — Run-ahead

**SQ6.1** As a player, I want less input lag.
- [ ] Single-instance run-ahead of 1–4 frames using the core's savestates, set per system
      (Q4).
- [ ] Turned off automatically, with a message, for cores whose savestates are too slow or
      not deterministic (measured at load).
- [ ] Off by default; the FPS counter shows when it's on.

## Q7 — Game-list conveniences

**SQ7.1** As a player with a large ROM folder, I want to find games quickly.
- [ ] Favourites, marked from LOAD GAME and shown first.
- [ ] Play time and last-played date per game, shown in the LOAD GAME info area.
- [ ] A system filter in LOAD GAME.

## Q8 — RetroAchievements

**SQ8.1** As a player, I want RetroAchievements in retroZ.
- [ ] `rcheevos` integration with the player's own account (entered by the player; the token,
      not the password, is stored).
- [ ] Hardcore mode turns off savestate loading, rewind, slow motion and cheats, as the
      service requires.
- [ ] Unlock pop-ups in ZSNES's message style.
- Needs an HTTP client, like SQ1.7's download story; schedule both together.

## Q9 — RetroArch shader presets

Shaders are a frontend feature, not a core one: libretro cores hand retroZ a frame, and
RetroArch's CRT, LCD and upscaling shaders run on it afterwards. retroZ has ZSNES's filter set
as built-in GLSL (M6). This epic adds RetroArch's own preset format, so the
[slang-shaders](https://github.com/libretro/slang-shaders) collection (CRT-Royale, Guest's CRT,
LCD grids, xBRZ, ScaleFX and the rest) runs in retroZ too. It lifts the v1.0 non-goal in
`plan.md` §1.2 for after 1.0.

**Approach:** [librashader](https://github.com/SnowflakePowered/librashader) (MPL-2.0) runs
`.slangp` presets with RetroArch's semantics. It covers multi-pass, feedback and history
textures, LUTs, parameters and the frame count. It has a C API and an OpenGL runtime, and
retroZ draws with OpenGL.
- It is written in Rust. Its loader header (`librashader_ld.h`) opens the library at run time,
  the way retroZ opens cores, so neither the build nor CI needs a Rust toolchain: a missing
  library just means no presets.
- Check before starting:
  - prebuilt libraries for Windows and macOS
  - its OpenGL 3.3 and 4.1 core paths (macOS stops at 4.1)
  - whether it can be bundled in the AppImage

  If one of these doesn't hold, the fallback is glslang plus SPIRV-Cross with retroZ's own
  preset runner. That is much more work.

**SQ9.1** As a player, I want to load a RetroArch `.slangp` preset.
- [ ] VIDEO gets a SHADER tab:
  - LOAD PRESET… (a file list like LOAD GAME)
  - the preset's name
  - CLEAR
- [ ] The preset runs on the game's native frame in place of the ZSNES filter. Choosing one
      turns the other off, since ZSNES's filters are themselves single-pass shaders.
- [ ] Hardware-rendered games (PlayStation, N64) work too, from the core's framebuffer texture.
- [ ] A preset that fails to compile falls back to no shader and shows librashader's error on
      the message line. The game keeps running.
- [ ] The preset is remembered globally, and per system or game with Q4.

**SQ9.2** As a player, I want to tune a preset's parameters.
- [ ] The SHADER tab lists the preset's `#pragma parameter`s with ZSNES-style sliders and
      DEFAULT, like CORE OPTIONS.
- [ ] Changed values save as a small `.slangp` that `#reference`s the original, as RetroArch
      does.

**SQ9.3** As a player, I want good presets without hunting for them.
- [ ] A curated set of slang-shaders, chosen by license and installed under `shaders/` in the
      data folder:
      - a CRT (crt-guest-advanced or crt-royale)
      - an LCD grid for the handhelds
      - xBRZ
      - ScaleFX

      Or a GET SHADERS download, using the same HTTP client as SQ1.7 and SQ8.1.
- [ ] Each shader's license ships with it. slang-shaders mixes GPL, MIT and public-domain files.

**SQ9.4** As a player, I want shaders to keep up.
- [ ] HISTORY and feedback textures survive pause and the GUI. The FILTERED GUI option applies
      the preset to the paused backdrop too.
- [ ] The FPS counter shows when a preset can't hold full speed. Heavy presets are labelled in
      the curated set.
- [ ] CI runs one preset headlessly on Linux (Mesa) and compares a frame hash.

## Q10 — Real Wii Remotes

Dolphin's plan ([docs/dolphin-plan.md](dolphin-plan.md), M12) covers emulated Wii Remotes
driven by a mouse and a gamepad. This epic adds real ones. It needs M12's core and CONFIG →
DEVICES.

**SQ10.1** As a player, I want to play Wii games with my own Wii Remotes.
- [ ] Find out how the libretro fork exposes Dolphin's real Wii Remote support (its HID and
      Bluetooth code), and which `Externals/` it needs (hidapi). Record it in the Dolphin plan.
- [ ] CONFIG → DEVICES offers REAL WII REMOTE for each port, with a SCAN button and a status
      line (CONNECTED, SEARCHING, NOT FOUND). Golden image.
- [ ] Pairing works on each OS:
      - **Linux:** BlueZ. Document the udev rule the AppImage can't install itself.
      - **Windows:** the system Bluetooth stack.
      - **macOS:** the Bluetooth usage description in `Info.plist`, and the entitlement under
        hardened runtime.
- [ ] Speaker audio and the IR camera work through the real remote. A remote that drops out
      shows a message and pauses nothing.
- [ ] Bluetooth passthrough (a USB Bluetooth adapter handed whole to the emulated Wii) is a
      separate story if wanted: it needs USB permissions on every OS.

## Q11 — Game Boy Advance link for the GameCube

Some GameCube games link to a Game Boy Advance (*The Legend of Zelda: Four Swords Adventures*,
*Final Fantasy Crystal Chronicles*, *Pokémon Colosseum*). Dolphin emulates the GBA with mGBA,
which M12 leaves out of the build. This epic adds it. It needs M12's core.

**SQ11.1** As a player, I want to use an emulated GBA as a GameCube controller.
- [ ] Find out how the libretro fork shows the GBA screens: a frontend has one picture, and
      Dolphin's Qt frontend opens a window for each GBA. Record the options in the Dolphin
      plan before building anything.
- [ ] Build the core with `USE_MGBA` on, and add mGBA's license to the core's licenses.
- [ ] CONFIG → DEVICES offers GBA for each GameCube port, with the GBA ROM to load in it. A
      GBA BIOS is optional, as it is for mGBA (CONFIG → BIOS already lists it).
- [ ] The GBA's own saves go to retroZ's GBA save folder, so the same game played alone keeps
      them.
- [ ] Keyboard and gamepad bindings for a GBA port, separate from the GameCube pad's.

