# Configuration

retroZ stores settings in `retroz.cfg` in its data directory. CONFIG changes apply immediately unless a setting depends on loading a new game. MISC → SAVE CFG writes the file, as does a normal exit.

## Video

The keys below are in `[video]`. Use CONFIG → VIDEO to edit them.

| Key | Default | Values |
|---|---:|---|
| `mode` | `2` | `0`–`4` are 1×–5× native, `5` is ratio-preserving fullscreen, `6` is stretched fullscreen, `7` is 6× native |
| `previous_windowed` | `2` | Windowed preset to restore on leaving fullscreen |
| `previous_fullscreen` | `5` | Fullscreen preset to use on entering fullscreen |
| `keep_4_3` | `1` | `1` enables aspect correction in ratio-preserving modes. SNES and NES use 4:3. Handhelds retain square pixels |
| `integer_scale` | `0` | `1` uses whole multiples of native height in ratio-preserving modes. Handhelds default to integer scaling |
| `vsync` | `1` | `1` requests vertical sync when the display refresh matches the core timing |
| `adaptive_sync` | `1` | `1` lets borderless fullscreen request SDL's adaptive swap interval on compatible drivers |
| `filter` | `0` | `0` off, `1` 2xSaI, `2` Super Eagle, `3` Super 2xSaI, `4` hq2x, `5` hq3x, `6` hq4x, `7` NTSC composite |
| `scanlines` | `0` | `0` off, `1` full, `2` 25%, `3` 50% |
| `grayscale` | `0` | `1` converts the game image to grayscale |
| `bilinear` | `0` | `1` enables bilinear final scaling. NTSC uses nearest-neighbor final scaling |
| `gamma` | `0` | `0`–`15`. Rebind the gamma shortcuts in MISC → MISC KEYS |
| `shader_preset` | empty | Global path to a RetroArch `.slangp` file. Set it in VIDEO → SHADER |
| `vulkan_presenter` | `0` | Start with the Vulkan window renderer and fall back to OpenGL if it cannot initialize. |

`[gui] filtered_gui` defaults to `1`. Set it to `0` or clear FILTERED GUI to keep the pause menu's pixels sharp with game filters enabled. In-game messages, snapshots and state thumbnails use their original pixels.

[Video filter reference and verification](zsnes-reference/video-filters.md)

[RetroArch shader setup and tuning](shaders.md)

## Front end

`[gui] frontend` picks what retroZ opens with: `library` (the default) shows your games by console,
with their pictures, and `zsnes` opens ZSNES's own GUI with the Load window, as retroZ always did.
The library's *Classic menus* open that GUI too, and Esc goes back.

The library keeps these keys in `[library]`:

| Key | Default | Values |
|---|---:|---|
| `folder0`, `folder1`... | none | The folders it looks for games in, numbered from 0 without gaps. Their subfolders are searched too, so list only the top one |
| `place` | `all` | What it shows: `all`, `favourites`, `recent` or a system's key such as `snes` |
| `sort` | `name` | `name`, `played`, `year` or `rating` |
| `tile_size` | `184` | `140`–`320`: the least width of a game in the grid |
| `details` | `0` | `1` shows the panel about the selected game |
| `videos` | `selected` | Which videos play: `selected` (the selected game's, or the one the mouse points at), `visible` (every game in sight, 12 at most) or `none`. The others show a picture |
| `video_sound` | `0` | `1` plays the selected video's sound, at the volume set for games |
| `interface_size` | `100` | `100`–`200`: percent. Library settings offers 100, 125, 150 and 200 |
| `window_width`, `window_height` | `1280`, `800` | The window's size, kept from the last run. While the library is the front end, loading a game doesn't resize the window |

Videos need `retroz-video`, a library that comes with the packages and that `./build.sh` makes
([packaging](packaging.md)). Without it, the library shows pictures. It also does while the system
asks for less motion (*Reduce motion* on a Mac, *Animation effects* off on Windows; retroZ doesn't
read this setting on Linux). Nothing plays while a game runs or the window can't be seen.

## GUI theme

The keys below are in `[gui]`. MISC → GUI OPTS → THEME picks the theme, and it changes at once
([themes plan](themes-plan.md)):

- **ZSNES** is ZSNES 1.51's look, pixel for pixel. Its COLOR sliders tint it.
- **Blackbird** draws the GUI in the Blackbird design system's look, sharp at any window size,
  with the system's mouse cursor. While it's the theme, GUI OPTIONS shows MODE (dark, light, or
  following the OS) and ACCENT in place of the COLOR sliders. The paused game shows in greys
  behind it.
- **Win32 Classic** isn't built yet, so it's greyed out.

| Key | Default | Values |
|---|---:|---|
| `theme` | `zsnes` | `zsnes`, `blackbird` or `win32`. A theme this build doesn't have yet falls back to `zsnes`, and the setting is kept |
| `blackbird_mode` | `dark` | `dark`, `light`, or `system` to follow the OS's light or dark appearance (an OS that doesn't say counts as dark) |
| `blackbird_accent` | `amber` | `amber`, `red`, `blue` or `green` |
| `win32_scheme` | `2000` | `2000` (Windows 2000 Standard) or `98` (Windows 98 Standard) |
| `win32_system_colors` | `0` | `1` takes Windows's own colors and dialog font (Windows only) |

## Analog sticks and rumble

The keys below are in `[input]`. They matter for PlayStation and Nintendo 64 games, which read analog sticks; there is no window for them.

| Key | Default | Values |
|---|---:|---|
| `analog_deadzone` | `15` | `0`–`90`: percent of a gamepad stick's travel ignored around the center. Travel past it is rescaled, so the stick still starts from zero |
| `analog_sensitivity` | `100` | `50`–`200`: percent. Above `100`, full tilt comes before the stick's edge |
| `keyboard_stick` | `1` | `1` lets each player's D-pad keys tilt the left stick too (8 directions), when no gamepad stick is moving it |
| `walk` | `key 225` | A binding (left Shift) that halves the keyboard stick's tilt, for walking |
| `rumble` | `1` | `1` passes the core's rumble to gamepads that have it |

Nintendo 64 C-buttons are on the right stick by default (Mupen64Plus-Next's own mapping); the core's options can move them to face buttons.

Each `[playerN]` section holds that player's bindings, named after the INPUT window's boxes (`up`, `a`, `turbo_x`, `down_left`, ...), and these retroZ keys:

| Key | Default | Values |
|---|---:|---|
| `l2`, `r2`, `l3`, `r3` | `key 20`, `key 26` (Q, W) for player 1 | Bindings for the RetroPad's other buttons (INPUT → MORE KEYS). A bound L2 or R2 is its trigger pulled all the way |
| `right_stick_up`, `right_stick_down`, `right_stick_left`, `right_stick_right` | `key 12`, `key 14`, `key 13`, `key 15` (I, K, J, L) for player 1 | Bindings that tilt the right stick, when the gamepad's right stick is centred |
| `core_device` | `1` | The libretro device id CONFIG → DEVICES chose for this port (`1` is the plain RetroPad, `0` none). A device the loaded core doesn't list for the port falls back to the RetroPad |

## Games

| Key | Default | Values |
|---|---:|---|
| `[options] allow_network_access` | `0` | Enables retroZ's HTTPS client. Downloads start when the player selects INSTALL or UPDATE in CONFIG → CORES. Turning this off cancels the active request |
| `[options] auto_patch` | `1` | `1` applies an IPS, UPS or BPS patch found next to the game when it loads (CONFIG → OPTIONS → ENABLE IPS AUTO-PATCHING). See [Patches](../README.md#patches-translations-and-hacks) |
| `[super_game_boy] game0`, `game1`... | none | Full paths of games that use bsnes in Super Game Boy mode. **GAME → LOAD → SUPER GAME BOY** toggles it for the highlighted Game Boy game |
| `[disc_systems] disc0`, `disc1`... | none | The system chosen for a disc image that doesn't show which one it is for: a system (`psx`, `psp`, `gamecube` or `wii`), a space and the file's full path. Delete a line while retroZ is closed to be asked again |

## Core options

Each core's own options are in a section named after it, such as `[core dolphin-emu]`, with the
core's keys and values. CONFIG → CORE OPTS changes them, and so does CONFIG → VIDEO → 3D. One key
there is retroZ's own:

| Key | Default | Meaning |
|---|---|---|
| `[core dolphin-emu] retroz_renderer` | `opengl` on Windows, `vulkan` on supported macOS | Selects the GameCube and Wii renderer when a game loads. Vulkan requires compatible Direct3D/OpenGL sharing on Windows or MoltenVK on macOS. OpenGL is used when the Vulkan capability check fails |

Cemu's core reads its own files in the BIOS folder's `Cemu` folder: `keys.txt` holds the keys of
Wii U disc images, one of 32 hexadecimal digits per line, and `log.txt` says what went wrong when a
game doesn't start. Its games' saves are in `wiiu/Cemu/mlc01` in the saves folder.

On macOS retroZ starts melonDS DS with `melonds_threaded_renderer = disabled` instead of the core's
`enabled`. The game waits for that thread in every frame, which makes it stutter while the Mac is
busy with other work. If a DS game is too slow all the time, turn "Threaded Software Renderer" back
on in CONFIG → CORE OPTS.

## Eden

`[paths] eden` is the optional absolute path to the standalone Eden executable or, on macOS,
its `.app` bundle. An empty value searches `~/.local/bin/eden` on Linux,
`~/Applications/eden.app` and `/Applications/eden.app` on macOS, or
`%LOCALAPPDATA%\Programs\Eden\eden.exe` on Windows. The launcher checks `PATH` last.
An invalid configured path is reported instead of falling back to another copy.
For example, with an alternate install location, edit `retroz.cfg` while retroZ is closed:

```ini
[paths]
eden=/home/player/local apps/eden/bin/eden
```

On macOS, a value like `/Users/player/Local Apps/eden.app` also works.

Set Eden's controls, console files and options in Eden itself. This key does not move Eden's
settings or saves into retroZ's data directory.

## Skyscraper

The library's *Get pictures and videos…* runs [Skyscraper](https://github.com/Gemba/skyscraper),
which has to be installed. retroZ looks for a program called `Skyscraper` (`Skyscraper.exe` on
Windows) in `.local/bin`, `bin` and `Applications` in your home folder, in `/usr/local/bin`,
`/opt/homebrew/bin` and RetroPie's folder, and in those of `PATH`. On Linux, an AppImage there may
keep the name it was downloaded with. If it is somewhere else, edit `retroz.cfg` while retroZ is
closed; then only this path counts:

```ini
[paths]
skyscraper=/home/player/tools/Skyscraper
```

What it finds is kept in the folder `skyscraper` in retroZ's data directory: `lists` and `media`
are what the library shows, and `cache` is Skyscraper's, which the videos in `media` are links to
on Linux and macOS. Deleting the whole folder removes everything that was got this way, and nothing
else.

Your ScreenScraper account, if you have one, belongs in Skyscraper's own settings, usually
`~/.skyscraper/config.ini`. retroZ doesn't ask for it or read it. A new file has both lines with a
`;` in front, which turns them off; remove it from both:

```ini
[screenscraper]
userCreds="NAME:PASSWORD"
```

## Shortcuts and cheats

| Key | Default | Values |
|---|---:|---|
| `[hotkeys] enable_button` | none | A gamepad binding. While set, gamepad shortcuts work only while it is held |
| `[hotkeys] disc_eject`, `disc_next`, `disc_previous` | none | GAME → DISC's shortcuts; they can be set in that window |
| `[hotkeys] game_focus` | `key 71` | Scroll Lock. Gives the whole keyboard to the core and turns every other shortcut off, until it is pressed again (MISC → MISC KEYS) |
| `[cheats] auto_load` | `0` | `1` loads the game's `.cht` file when it opens (CHEAT → AUTO-LOAD .CHT FILE) |

Bindings are written `key N` (an SDL scancode), `pad P button B` or `pad P axis A +` / `-`.

### Downloading cores

Enable **ALLOW NETWORK ACCESS** in **CONFIG → OPTIONS**, then open **CONFIG → CORES**.
Select a system and choose **INSTALL** or **UPDATE**. For GPLv3 or non-commercial cores,
the license appears before the download starts. **CANCEL** stops the current download.

The core and its license go to the folder selected by **CONFIG → PATHS → CORES**.
retroZ checks the release's signed list, the downloaded archive, the library and the
license before replacing a core. A rejected download leaves the previous library in place.
Normal startup and opening the CORES window do not make network requests.

## Movies and video dumps

Open **MISC → MOVIE OPT** while playing. Pick one of the ten slots and choose
**NOW**, **POWER** or **RESET** as the starting point. **RECORD** resumes the game
and captures its controller input. Return to the window and press **STOP** to save.
**PLAY** restores the movie's starting state and feeds its recorded input to the core.
Movie files are named `Game.0.rzm` through `Game.9.rzm` in the game's savestate folder.

Use **INSERT**, **PREVIOUS** and **NEXT** to add or revisit chapters. Click the box
beside a chapter button to bind its in-game shortcut. Digits select a slot, N/P/R
select the starting point, D toggles the frame counter and Tab switches tabs.

The movie checks the game and core name and alerts you if the core version differs.
Use the same core options and devices as the recording. WonderSwan and Lynx keep
the recorded display orientation during the movie. Finish the movie before changing
discs, loading a state, rewinding or using cheats. Playback keeps the existing
battery save in memory and restores it when the movie stops.

On **DUMPING**, select **LIVE PLAY** or **MOVIE**, then choose **DUMP**. The movie
option plays the selected slot and saves the video when playback finishes. For live
play, return to the window and press **STOP**. **INCLUDE VIDEO FILTERS** captures the
current filter or shader with the game picture. Files go in the **SNAPSHOTS**
folder as `.avi`, with lossless PNG frames and stereo PCM audio timed at the
core's rates. A dump ends when its audio or video format changes or it reaches 2 GB.

## PlayStation 2, Nintendo 3DS and Switch

**LOAD GAME** recognizes PS2 discs by the `BOOT2` entry in the disc's `SYSTEM.CNF`.
Install the LRPS2 core on x86-64 or the ARMSX2 core on ARM64 to play in retroZ, with
the BIOS and resources in the directories documented by the core. If retroZ cannot
open an installed PS2 core, it looks for standalone PCSX2. [LRPS2](https://docs.libretro.com/library/lrps2/) · [ARMSX2](https://docs.libretro.com/library/armsx2/)

Nintendo 3DS files open in the Azahar libretro core when retroZ can load it. The
standalone Azahar app is the fallback. The core's **CORE OPTS** includes screen layout,
rendering and touch settings. [Azahar core](https://docs.libretro.com/library/azahar/)

For standalone apps, retroZ searches the usual app folders, PATH and installed
Flatpaks on Linux. Set `pcsx2`, `azahar` or `eden` under `[paths]` to use an
absolute executable path or a macOS app bundle. When the standalone emulator exits,
the previous retroZ game can resume from its paused session.

Switch files open in Eden. On Windows x86-64, `python tools/install-eden.py` installs
Eden's pinned release ZIP in `%LOCALAPPDATA%\Programs\Eden`. On Apple Silicon
and Linux, the same script builds the source pinned by the checkout. Use
`--install-to DIR` to choose a different location.
