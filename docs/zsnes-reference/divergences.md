# Where retroZ differs from ZSNES 1.51

retroZ copies ZSNES 1.51's GUI from its source code. ZSNES was a SNES emulator with its own renderer and sound engine, and retroZ is a front end for libretro cores, so some settings mean nothing in retroZ or need a new meaning. This page lists every such decision, window by window. Anything not listed behaves as in ZSNES.

A setting retroZ can't honor is still drawn where ZSNES had it, but greyed out (its label in the darker shadow color) and not clickable. ZSNES itself had no greyed-out window controls; it hid options instead. Showing them greyed keeps every window's layout as in ZSNES.

Some settings are kept and editable now but take effect in a later milestone; the table marks them **M5** or **M6**.

## Menus

| Item | retroZ |
|---|---|
| GAME → SAVE STATE, OPEN STATE, PICK STATE | Say "isn't available yet" (M5) |
| CONFIG → DEVICES, CHIP CFG | Say "isn't available yet". ZSNES's SNES mouse, Super Scope and NSS DIP switches need core support retroZ doesn't have yet |
| CONFIG → CORE OPTS | retroZ addition, after SPEED and a separator: the loaded core's own options |
| CHEAT → ADD CODE, BROWSE, SEARCH | Say "isn't available yet" (M5) |
| NETPLAY → INTERNET | Greyed out, as in ZSNES 1.51 |
| MISC → MOVIE OPT, KEY COMB. | Say "isn't available yet" |
| MISC → SAVE CFG | Writes `retroz.cfg` (ZSNES wrote `zsnesl.cfg` and friends) |

## LOAD GAME

| Control | retroZ |
|---|---|
| File list | Lists the extensions of every system retroZ supports, plus `.zip` |
| SNES HEADER NAME | Reads the internal name of SNES ROMs, as ZSNES did. Other systems' files show their file name. ZSNES also checked the opcodes at the reset vector, but read them from the ROM that happened to be loaded; retroZ scores the header without them |
| Drives | ZSNES's Windows build listed drives as `[C:]`; retroZ does the same on Windows and lists mounted volumes the same way on macOS |
| FORCE NTSC / PAL | Sets the SNES core's region option (`snes9x_region`) when the next game loads, over any value CORE OPTIONS set |
| FORCE LOROM / HIROM | Kept, but the Snes9x core has no option for it, so it has no effect |
| Recent games | Games loaded from the command line or by dragging a file onto the window are added too |

## INPUT DEVICE

| Control | retroZ |
|---|---|
| Device list | NONE and KEYBOARD/GAMEPAD, as in ZSNES's SDL build. Every player starts on KEYBOARD/GAMEPAD (ZSNES started players 2–5 on NONE), so a second gamepad works without setup |
| Key boxes | Take a key, a gamepad button or a stick direction. Pad controls are named `1A ` (pad 1's south button), `1LU` (pad 1's left stick up) and so on, in ZSNES's three characters |
| Gamepads | Besides the bound controls, each player's gamepad (by connection order) works with the usual layout, so pads need no setup |
| GAME SPECIFIC | Keeps this game's layout in `games/<game>.cfg` in the data directory |
| Button labels | Always the SNES's; other systems' labels arrive with them (M4, M7) |

## OPTIONS

| Control | retroZ |
|---|---|
| SYSTEM switches | ZSNES's Windows build only; retroZ shows them on every OS. PAUSE EMU IN BACKGROUND and DISABLE POWER MANAGEMENT work; INCREASE EMU PRIORITY is greyed out |
| ENABLE MMX SUPPORT | Not shown, as on ZSNES's SDL build |
| GFX ENGINES | Greyed out: the core does the rendering |
| ENABLE IPS AUTO-PATCHING | Greyed out until retroZ applies patches itself |
| LOG ROM INFO | Writes the game and core to `retroz.log` |
| SHOW ROM INFO ON LOAD, overlays, messages, SSHOTS | Kept; used from M5 |

## VIDEO CONFIG

| Control | retroZ |
|---|---|
| MODES list | retroZ's own: windows of 1× to 5× the GUI's 256×224, and fullscreen keeping the aspect ratio (R) or stretching (S). The window stays resizable in every mode. ZSNES's CUSTOM resolution boxes are left out |
| R (keep ratio) | Keeps the core's 4:3 with USE 4:3 RATIO on, square pixels with it off |
| FILTERS tab | BILINEAR FILTER (ZSNES's OpenGL builds) smooths the scaling. VSYNC (ZSNES's Windows build) is shown on every OS. 2xSaI, Super Eagle, HQ, NTSC, scanlines and grayscale are greyed out until retroZ's shader pipeline (M6) |
| NTSC tabs | Not shown until the NTSC filter exists (M6) |
| Menu bar's fullscreen button | Switches between the last windowed and last fullscreen modes, as ZSNES's SwitchFullScreen did |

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
| STATES | Where ZSNES had SPCS: savestates (M5). It starts out as the saves folder, where ZSNES kept them |
| BIOS | The libretro system directory, where cores look for BIOS files |
| CORES | An extra folder searched for cores before the built-in ones |

Changes apply from the next game loaded.

## SAVE OPTIONS

DO NOT SAVE SRAM and SRAM CHECK+SAVE (save every 5 seconds instead of 30) work now. The rewind, slot and state settings and the state shortcut boxes are kept for M5.

## SPEED OPTIONS

All settings and shortcut boxes are kept for M5's speed control.

## MISC KEYS

All shortcut boxes are kept for M5's hotkeys. CHAT (netplay), SAVE SPC, NEW GFX ENG, BG WINDOW and OFFSET MODE are greyed out: they belonged to ZSNES's own netplay, sound engine and renderer.

## GUI OPTIONS

| Control | retroZ |
|---|---|
| MICE WRAP GUI WIN | Greyed out: the pointer follows the system cursor, which can't wrap around the window |
| USE CUSTOM FONT | Greyed out (ZSNES read it from a file retroZ doesn't have) |
| CTRL GUI W/GPAD1 | On by default (ZSNES: off) |
| FILTERED GUI | Kept; matters once filters exist (M6) |
| Windows-only switches | ZSNES's Windows build added TRAP MOUSE CURSOR, WHEEL MICE SCROLL and three MAIN WINDOW OPTIONS; retroZ shows the SDL build's layout on every OS. The mouse wheel always scrolls lists |

## ABOUT

Shows retroZ's version and OS, credits the ZSNES team, and names the loaded core, its version and license (for the cores retroZ knows; libretro doesn't report licenses). The two buttons open retroZ's project page and documentation instead of zsnes.com.

## CORE OPTIONS (retroZ)

Not in ZSNES. It lists the loaded core's options in a ZSNES-style list: Left/Right or the arrow buttons change the highlighted option, DEFAULT resets it, and a second click on a row steps its value. Changes apply at once and are remembered per core.

## Settings file

ZSNES 1.51 kept its settings in several files (`zsnesl.cfg`, `zinput.cfg`, `zguicfg.dat`). retroZ keeps them in one INI file, `retroz.cfg`, written on exit and by MISC → SAVE CFG. A value that can't be read falls back to its default and is reported in the log; the other settings still load.
