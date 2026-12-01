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

`[gui] filtered_gui` defaults to `1`. Set it to `0` or clear FILTERED GUI to keep the pause menu's pixels sharp with game filters enabled. In-game messages, snapshots and state thumbnails use their original pixels.

[Video filter reference and verification](zsnes-reference/video-filters.md)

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

## Games

| Key | Default | Values |
|---|---:|---|
| `[options] auto_patch` | `1` | `1` applies an IPS, UPS or BPS patch found next to the game when it loads (CONFIG → OPTIONS → ENABLE IPS AUTO-PATCHING). See [Patches](../README.md#patches-translations-and-hacks) |

## Shortcuts and cheats

| Key | Default | Values |
|---|---:|---|
| `[hotkeys] enable_button` | none | A gamepad binding. While set, gamepad shortcuts work only while it is held |
| `[hotkeys] disc_eject`, `disc_next`, `disc_previous` | none | GAME → DISC's shortcuts; they can be set in that window |
| `[cheats] auto_load` | `0` | `1` loads the game's `.cht` file when it opens (CHEAT → AUTO-LOAD .CHT FILE) |

Bindings are written `key N` (an SDL scancode), `pad P button B` or `pad P axis A +` / `-`.
