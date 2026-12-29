# Where retroZ differs from ZSNES 1.51

retroZ copies ZSNES 1.51's GUI from its source code. ZSNES was a SNES emulator with its own renderer and sound engine, and retroZ is a front end for libretro cores, so some settings mean nothing in retroZ or need a new meaning. This page lists every such decision, window by window. Anything not listed behaves as in ZSNES.

A setting retroZ can't honor is still drawn where ZSNES had it, but greyed out (its label in the darker shadow color) and not clickable. ZSNES itself had no greyed-out window controls; it hid options instead. Showing them greyed keeps every window's layout as in ZSNES.


## Menus

| Item | retroZ |
|---|---|
| GAME → SAVE STATE, OPEN STATE, PICK STATE | As in ZSNES: STATE CONFIRM asks first, STATE SELECT picks the slot |
| GAME → DISC | retroZ addition, after PICK STATE (QUIT moves down a row): the DISC window lists a multi-disc game's discs, opens and closes the tray, and holds the disc shortcuts. Greyed out for games whose core can't change discs |
| CONFIG → DEVICES | retroZ's own window (see DEVICES below), in place of ZSNES's SNES mouse, Super Scope and multitap choices |
| CONFIG → CHIP CFG | Says "isn't available yet": ZSNES's NSS DIP switches need core support retroZ doesn't have yet. Disabled while a known non-SNES system is loaded |
| CONFIG → CORE OPTS | retroZ addition, after SPEED and a separator: the loaded core's own options. The CONFIG drop-down is one character wider than ZSNES's (9, not 8) so that CORE OPTS fits inside it |
| CONFIG → BIOS | retroZ addition, after CORE OPTS: the BIOS folder and each BIOS file the default cores use (found, missing or a bad dump, by MD5). It opens by itself when a PlayStation game is opened without a BIOS |
| CHEAT → ADD CODE, BROWSE, SEARCH | As in ZSNES; see CHEAT and CHEAT SEARCH below |
| NETPLAY → INTERNET | Greyed out, as in ZSNES 1.51 |
| MISC → KEY COMB. | Says "isn't available yet" |
| MISC → SAVE CFG | Writes `retroz.cfg` (ZSNES wrote `zsnesl.cfg` and friends) |

## LOAD GAME

| Control | retroZ |
|---|---|
| File list | Lists the extensions of every system retroZ supports, plus `.zip`, and `.bin` or `.rom` files whose header retroZ recognizes |
| SNES HEADER NAME | Reads the internal name of SNES ROMs, as ZSNES did. Other systems' files show their file name. ZSNES also checked the opcodes at the reset vector, but read them from the ROM that happened to be loaded; retroZ scores the header without them |
| Drives | ZSNES's Windows build listed drives as `[C:]`; retroZ does the same on Windows and lists mounted volumes the same way on macOS |
| FORCE NTSC / PAL | Sets the SNES core's region option (`snes9x_region`) when the next game loads, over any value CORE OPTIONS set |
| FORCE LOROM / HIROM | Kept, but the Snes9x core has no option for it, so it has no effect |
| Recent games | Games loaded from the command line or by dragging a file onto the window are added too |
| Sufami Turbo | ZSNES 1.51 loaded a single `.st` through LOAD and linked two cartridges through the command line. retroZ opens the first the same way. Select a second cartridge in GAME → LOAD and choose CART B. CONFIG → BIOS shows `STBIOS.bin`, whose path ZSNES set in CONFIG → PATHS |
| Satellaview | Both open `.bs` directly. ZSNES had a separate BIOS path for `BS-X.bin`, which retroZ checks in CONFIG → BIOS. Snes9x uses the image for the memory packs that need it |
| Super Game Boy | ZSNES 1.51 did not emulate the Game Boy hardware. retroZ offers a per-game SUPER GAME BOY checkbox in LOAD and runs the .gb file in bsnes with the supplied boot image |

The add-on comparison follows the [ZSNES 1.51 manual](https://sources.debian.org/data/main/z/zsnes/1.510%2Bbz2-10.1/docs/readme.htm/games.htm#special_carts).

## INPUT DEVICE

| Control | retroZ |
|---|---|
| Device list | NONE and KEYBOARD/GAMEPAD, as in ZSNES's SDL build. Every player starts on KEYBOARD/GAMEPAD (ZSNES started players 2–5 on NONE), so a second gamepad works without setup |
| Key boxes | Take a key, a gamepad button or a stick direction. Pad controls are named `1A ` (pad 1's south button), `1LU` (pad 1's left stick up) and so on, in ZSNES's three characters |
| Gamepads | Besides the bound controls, each player's gamepad (by connection order) works with the usual layout, so pads need no setup |
| GAME SPECIFIC | Keeps this game's layout in `games/<game>.cfg` in the data directory |
| Button labels | Always the SNES's; other systems' labels arrive with them (M4, M7) |
| MORE KEYS | retroZ addition: a check box that swaps the TURBO and DIAGONALS boxes for the RetroPad's L2, R2, L3 and R3 and the four right-stick directions (the GameCube's triggers and C-stick). The window opens on this page when the game's core names any of them; boxes the core doesn't name are hidden. SET KEYS also asks for them on this page |

## DEVICES (retroZ)

ZSNES 1.51's CONFIG → DEVICES chose SNES add-ons. retroZ asks the loaded core which devices each controller port can have (libretro's controller info) and lists them as radio buttons, one tab per port: Dolphin's GameCube Controller, Wii Remote and Nunchuk, Classic Controller and so on, or a SNES core's mouse and Super Scope. A choice applies at once and is saved with the system's input settings (or the game's, with GAME SPECIFIC). The window is 250×188 pixels rather than ZSNES's 200×120, to fit Dolphin's twelve Wii devices; long names drop their longest words ("WIIMOTE + MOTIONPLUS + CLASSIC .. PRO"). Up and Down step through the list and Tab picks the next port. Devices the frontend can't feed (Dolphin's Real Wii Remote) aren't listed.

## OPTIONS

| Control | retroZ |
|---|---|
| SYSTEM switches | ZSNES's Windows build only; retroZ shows them on every OS. PAUSE EMU IN BACKGROUND and DISABLE POWER MANAGEMENT work; INCREASE EMU PRIORITY is greyed out |
| ENABLE MMX SUPPORT | Not shown, as on ZSNES's SDL build |
| GFX ENGINES | Greyed out: the core does the rendering |
| ENABLE IPS AUTO-PATCHING | Applies IPS patches as ZSNES did, and UPS and BPS patches too (BPS first, then UPS, then IPS). The patch can be next to the game, next to its zip (named after the zip or the game inside), or inside the zip. A message says whether it was applied; ZSNES patched silently. UPS and BPS patches for another ROM are refused, and a UPS or BPS patch made for a SNES ROM without the 512-byte copier header still applies to a dump that has one |
| LOG ROM INFO | Writes the game and core to `retroz.log` |
| SHOW ROM INFO ON LOAD | Shows four lines as ZSNES did, with what retroZ knows instead of the SNES header details: the name (the SNES header name for SNES games) and system, the core and its version, NTSC or PAL, and the CRC32 |
| FPS AT START, CLOCK, 12-HOUR CLOCK, CLOCK BOX, SMALL MESSAGES, TRANSPARENT MESSAGES | Work, drawn over the game as ZSNES drew them (see In-game messages) |
| SSHOTS: BMP / PNG | Work. Snapshots are the core's picture at its own size, without GUI or messages |

## VIDEO CONFIG

| Control | retroZ |
|---|---|
| 3D tab | retroZ addition, after FILTERS: a 3D core's internal resolution (Dolphin, SwanStation, Beetle PSX HW, Mupen64Plus-Next), the same setting as in CORE OPTS. For Dolphin it is a list of its video settings instead, with presets and an APPLY button for those that need the game loaded again. Tab cycles through the three tabs |
| MODES list | Native window sizes from 1× to 6×. Borderless fullscreen keeps the aspect ratio (R) or stretches (S). A size that wouldn't fit the desktop (the DS's 256×384 picture at 3×, say) drops to the largest that does |
| R (keep ratio) | USE 4:3 RATIO selects 4:3 for SNES and NES. Clear it for square pixels. INTEGER SCALE uses whole multiples of the source height when the image fits |
| FILTERS tab | Supports bilinear interpolation, the SaI family, HQ2x–HQ4x, NTSC, the three scanline strengths and grayscale. [Video filter reference](video-filters.md) |
| NTSC | Uses the composite preset. The original 1.51 NTSC basic and advanced tuning panels are outside the current video screen |
| Fullscreen | The menu-bar button and Alt+Enter (Control+Command+F on macOS) switch between the last windowed and borderless fullscreen modes |

## Movie options

MOVIE OPTIONS uses the Controls and Dumping tabs, slots 0–9 and the button positions
from ZSNES 1.51. Controls includes NOW, POWER and RESET, the chapter buttons and their
bindings, and DISPLAY FRAME COUNTER. retroZ uses a libretro starting state and its own
movie format. The Dumping tab selects live play or a movie, with the current video
effects as an option.

## SOUND CONFIG

| Control | retroZ |
|---|---|
| DISABLE SPC EMULATION, SIMULATE SURROUND SOUND | Greyed out |
| ENABLE SOUND, STEREO, REVERSE STEREO, VOLUME LEVEL | Applied to the core's audio as it plays |
| SAMPLING RATE | Shows AUTO and can't be changed: the core picks its rate and retroZ resamples to the sound device's |
| INTERPOLATION | Sets the Snes9x core's `snes9x_audio_interpolation` (none, gaussian, cubic) at once. CORE OPTIONS can set it too; the last change wins. ZSNES's 8-POINT needed MMX support and isn't shown |
| LOWPASS | Greyed out |

## SETUP PATHS

ZSNES's SPC-dump folder and its SNES base-cart BIOS and SPC7110 graphics-pack folders have no use in retroZ. In their place:

| Box | retroZ |
|---|---|
| SAVES, SNAPSHOTS | As in ZSNES: battery saves and screenshots |
| STATES | Where ZSNES had SPCS: savestates. It starts out as the saves folder, where ZSNES kept them |
| BIOS | The libretro system directory, where cores look for BIOS files |
| CORES | An extra folder searched for cores before the built-in ones |

Changes apply from the next game loaded.

## SAVE OPTIONS

Every setting works as in ZSNES: DO NOT SAVE SRAM, SRAM CHECK+SAVE (every 5 seconds instead of 30), the rewind depth and interval, AUTO INCREMENT SAVE SLOT, START AT LATEST SAVE, AUTO STATE SAVE/LOAD (the `.zss` state, saved when the game closes and loaded when it opens), PAUSE AFTER LOADING and REWINDING, and LOAD SRAM WITH STATE. With LOAD SRAM WITH STATE off, retroZ puts the battery save back after the core loads a state, since libretro states always include it.

## SPEED OPTIONS

FAST FORWARD, SLOW DOWN, TOGGLED FFWD/SLWDWN, the ratios, EMU SPEED and its shortcuts, PAUSE GAME and INCR FRAME work as in ZSNES. Sound is silent while the game runs faster or slower than normal, or is paused. INCR FRAME pauses the game, then advances one frame per press.

retroZ draws every frame the core makes, so AUTO FRAME RATE, FRAME RATE and MAX FRAME SKIP are kept but don't skip frames. The frame rate shortcuts still change the setting and show ZSNES's message.

## MISC KEYS

CHAT, SAVE SPC, NEW GFX ENG, BG WINDOW and OFFSET MODE are greyed out. The BG1–4 and OBJ layer, sound channel and DISPLAY BATTERY shortcuts require support from the core. M6 applies the GAMMA shortcuts to the final game image with ZSNES's 0–15 levels. [Hotkey reference](hotkeys.md)

A retroZ addition, set in `retroz.cfg` only: `[hotkeys] enable_button`. While it is bound, shortcuts bound to a gamepad work only with that button held, so pad buttons can be both game controls and shortcuts. Keyboard shortcuts always work.

## Savestates

| | retroZ |
|---|---|
| Slots | ZSNES 1.51's 100 slots: ten slots on each of ten slot levels. Files are named as ZSNES named them: `<game>.zst` for slot 0, `.zs1` to `.zs9`, then `.z10` to `.z99`, and `.zss` for the auto state |
| Location | The SETUP PATHS → STATES folder (by default the saves folder, where ZSNES kept them), in the `nes/`, `gb/`, `gbc/` or `gba/` subfolder for those systems |
| Contents | The core's own state (`retro_serialize`) in a retroZ container: the core's name and version, the time, and ZSNES's 64×56 picture. A state from another core version still loads if the core accepts it; the log says so. ZSNES's own `.zst` files can't be loaded: they hold ZSNES's emulator state, not the core's |
| Messages | ZSNES's: "STATE 3 SAVED.", "STATE 3 LOADED.", "UNABLE TO LOAD STATE 3.", "UNABLE TO SAVE." A file retroZ can't read says "STATE 3 TOO OLD.", and a core that can't save states says "STATES NOT SUPPORTED BY CORE." |
| F3 (PICK STATE shortcut) | ZSNES's in-game slot picker with the slot's picture. The cursor blinks about four times a second |
| Rewind | As in ZSNES: one state every REWIND INTERVAL fifths of a second, kept only while a rewind shortcut is bound |

## In-game messages

Messages, the FPS counter, the clock, the ROM info and the F3 picker are drawn as ZSNES drew them into the game picture: the same font, place, colors and 120-frame duration. For SNES games they line up with the picture exactly. Games of other sizes get them in a 256×224 area fitted to the window, like the GUI.

Core messages (`SET_MESSAGE`) are shown the same way for the time the core asks. ZSNES's 8×8 font has only letters, digits and a little punctuation; other characters are left blank, as ZSNES had no glyphs for them.

The FPS counter shows the frames the game ran in the last second and the rate it should run at. Snapshots show "SNAPSHOT SAVED." (ZSNES saved them silently); they are named `<game>_00000.png` (or `.bmp`) in the SNAPSHOTS folder, as ZSNES named them.

## CHEAT

| Control | retroZ |
|---|---|
| Codes | Go to the core (`retro_cheat_set`), which accepts its system's formats: Game Genie and Pro Action Replay for SNES, and the usual ones for other systems (see [cheats.md](../cheats.md)). Snes9x no longer reads Gold Finger codes, so the help line names Game Genie and PAR only, and on other systems names their formats. retroZ checks a code before adding it and shows "INVALID CODE." for one the core couldn't read. The code box takes 64 characters (ZSNES: 14), for multi-line codes; without a description, the code's type is used |
| List | Shows CODE, TGL and DESCRIPTION. ZSNES showed each code as an address and value; retroZ shows the code as typed (shortened with ".." when it doesn't fit; the selected one is shown in full under the list), and RAM cheats from CHEAT SEARCH as address=value |
| FIX | Not possible: the core owns the game's memory. It says so |
| SAVE / LOAD | The game's `.cht` file, next to its battery save as ZSNES kept it. retroZ writes RetroArch's text format, so RetroArch's cheat files work too, and reads ZSNES's binary `.cht` files (as PAR codes) |
| Scroll bar | The arrows and clicks scroll; the thumb can't be dragged yet |

## CHEAT SEARCH

ZSNES's four steps (size and search type, search, results, add) work as in ZSNES, including the exact search's match of one less than the value, over the game's RAM on every system: SNES WRAM, NES internal and cartridge RAM, Game Boy WRAM and HRAM, GBA EWRAM and IWRAM, PlayStation and N64 main RAM ([cheats.md](../cheats.md)). Addresses show as the system's own (`7E0000` up for SNES, `02000000` for GBA, `80000000` for PlayStation and N64); the result columns move right for 8-digit addresses. The cheats it adds are written into that RAM before every frame, as ZSNES did. PAR CODE EQUIVALENT is shown for SNES; other systems show CODE EQUIVALENT in their usual RAM-write format, in a wider box for 8+4-digit codes. N64 values are big-endian. For a core that exposes no RAM, CHEAT → SEARCH says "CHEAT SEARCH ISN'T AVAILABLE FOR THIS CORE." As in the CHEAT window, the result list's scroll bar can't be dragged yet.

## GUI OPTIONS

| Control | retroZ |
|---|---|
| MICE WRAP GUI WIN | Greyed out: the pointer follows the system cursor, which can't wrap around the window |
| USE CUSTOM FONT | Greyed out (ZSNES read it from a file retroZ doesn't have) |
| CTRL GUI W/GPAD1 | On by default (ZSNES: off) |
| FILTERED GUI | Applies the active video effects to the pause menu. In-game messages and the slot picker remain separate overlays |
| THEME | retroZ addition, on a row below the color sliders (the window is 12 rows taller than ZSNES's): ZSNES (Z), BLACKBIRD (L) and WIN32 (I). Themes this build doesn't have yet are greyed out, and choosing one says so ([themes plan](../themes-plan.md)) |
| MODE, ACCENT | retroZ additions, shown in place of COLOR and its sliders while Blackbird is the theme. They have no shortcut letters, like the COLOR choices they replace |
| Windows-only switches | ZSNES's Windows build added TRAP MOUSE CURSOR, WHEEL MICE SCROLL and three MAIN WINDOW OPTIONS; retroZ shows the SDL build's layout on every OS. The mouse wheel always scrolls lists |

## ABOUT

Shows retroZ's version and OS, credits the ZSNES team, and names the loaded core, its version and license (for the cores retroZ knows; libretro doesn't report licenses). The two buttons open retroZ's project page and documentation instead of zsnes.com.

## CORE OPTIONS (retroZ)

Not in ZSNES. It lists the loaded core's options in a ZSNES-style list: Left/Right or the arrow buttons change the highlighted option, DEFAULT resets it, and a second click on a row steps its value. Changes apply at once and are remembered per core.

## Settings file

ZSNES 1.51 kept its settings in several files (`zsnesl.cfg`, `zinput.cfg`, `zguicfg.dat`). retroZ keeps them in one INI file, `retroz.cfg`, written on exit and by MISC → SAVE CFG. A value that can't be read falls back to its default and is reported in the log; the other settings still load.
