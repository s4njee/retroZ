# ZSNES 1.51 GUI: how it works and how retroZ reproduces it

retroZ's GUI is a port of the ZSNES 1.51 GUI code (`src/gui/*.asm`, `*.inc`), not a redrawing from screenshots. The data tables (font, icons, pointer, snow) are extracted verbatim by `tools/extract-zsnes-assets.py`; the drawing routines are translated one by one and name the routine they follow. Source and license: [assets/zsnes/PROVENANCE.md](../../assets/zsnes/PROVENANCE.md).

## Frame buffer

- 8-bit palette indices in a buffer **288 bytes wide** with a **16-byte left margin** (`vidbuffer`). GUI pixel (x, y) is byte `y*288 + x + 16`.
- The screen shows rows **1..224**, columns 16..271. Row 0 is never visible (like SNES line 0), which is why the menu bar is drawn from y = 1.
- Each frame: restore the backdrop (`GUIUnBuffer`) → background effect (`DrawSnow`, `DrawWater`, `DrawBurn` or `DrawSmoke`) → windows back to front (`DisplayBoxes`) → menu bar (`DisplayMenu`) → pointer (`DrawMouse`) or key prompt → message line → convert through the palette (`vidpastecopyscr`).
- The modern ZSNES builds (Windows/SDL) use the 16-bit palette `GUISetPal16`, giving RGB565 colors. retroZ uses that one, expanding to 8 bits per channel by bit replication.

## Backdrop

When the GUI opens, every pixel of the last game frame becomes `table[(R5 + G5 + B5) / 2]` — the 5-bit red, the top 5 bits of green and 5-bit blue — where `table` is the 47-entry `.multab` in `GUISetPal16`. The result is palette index 1..30 (31 is in the table but can't be reached), a grey ramp tinted by the GUI background color (default 15/10/31, a blue-purple). Without a game everything is index 1.

## Palette

| Indices | Use | Derived from |
|---|---|---|
| 0 | black | |
| 1..31 | backdrop ramp | `i + GUIRAdd/GAdd/BAdd` |
| 32..63 | grey (menu text) | `2i`, overflowing the 6-bit fields (low red and green bits end up set) |
| 64..71 | menu-bar gradient | title color (`GUITRAdd` …), brightest at 64 |
| 72, 73 | menu highlight bar | fixed |
| 96..127 | backdrop in shadow | 3/4 of the backdrop ramp |
| 128..147 | orange (pointer) | fixed ramp |
| 148..152 / 153..157 / 158..162 | window colors for the front window / one behind / further back | window color (`GUIWRAdd` …) |
| 163..167 | yellow, red, black accents | fixed |
| 168..187 | window colors in shadow | window color |
| 189..220 | grey ramp (icons, title bars, text) | fixed |
| 221..223 | green text | fixed |
| 224..238 | red box, snow (228..231), underline (232), misc | fixed |

## Metrics

- Menu bar: rows 1..15, x 0..229, gradient 71→64→71; boxes GAME 17–47, CONFIG 52–94, CHEAT 99–135, NETPLAY 140–188, MISC 193–223, recent-games arrow 4–12. Window buttons at 233–242 and 244–253 (the Windows build splits the left one into maximize/minimize).
- Drop-downs: 10-pixel rows starting at y = 20; highlight bar 9 rows tall; separators are three lines (40/45/42).
- Windows: 10-pixel title bar (gradient 209→199), body in `GUIWincol+2`, borders `+3` (left), `+1` (right), `+0` (bottom); shadow 3 pixels down-right over the backdrop only. Close icon at the top right.
- Fonts: 5×5 glyphs on a 6-pixel advance. Menu text uses a built-in diagonal gradient (`color - row - column + 1`); window text is flat. Lowercase maps to uppercase; bytes 0xA1–0xDF are halfwidth katakana.
- Window positions and sizes: `GUIwinposxo/yo`, `GUIwinsizex/y` in `gui.asm` (copied into `src/gui/Gui.cpp`).

## Timing

The GUI clock runs at **36 Hz** (`GUI36hzcall`). Snow: the first flake starts falling after 30 s in the GUI, then one more every 18 ticks (½ s) up to 200; the snow state persists between GUI visits. Snow only moves while it is the chosen effect, then catches up (`SnowMover`). Messages (`GUICTimer`) last 50 ticks. On 25 December a sleigh crosses once all 200 flakes are falling. The other effects advance once per drawn frame, not per tick. The text cursors blink with `GUILDFlash` (a 16-tick cycle); double clicks must land within 30 ticks (`GUIDClickTL`).

## Windows

Each ZSNES window is a class in `src/gui/screens/` with ZSNES's three entry points: its drawing (`DisplayGUI*`), its click handler (`DisplayGUI*Click`) and its keys (`GUI*Keys`). The controller (`Gui`) owns the window stack, the menus and ZSNES's mouse holds:

| ZSNES | retroZ | Used for |
|---|---|---|
| `GUIHold` 1 | window move | dragging a title bar |
| `GUIHold` 4, `GUIPHoldbutton` | `holdButton` | buttons: drawn pressed while the pointer stays on them, act on release |
| `GUIHold` 3, `GUIWindowMove` | `holdBox` | lists and scroll bars: the window's `drag` runs every frame with the pointer clamped to the box |
| `GUIHold` 2, 5, 6, 7 | `holdSlider` | sliders: the window's click handler runs every frame with the pointer pinned to the slider's row |

As in ZSNES, holds run once per frame even when the mouse is still, which is what makes held scroll arrows repeat (`GUIScrolTim1/2`: a step, then pauses of 3, 3, 3, 2, 2, 2 ticks, then one step per tick).

`guipresstest` (a key box was clicked) and `guipresstestb` (INPUT's SET KEYS) were blocking loops in ZSNES. retroZ draws the same box over the GUI and hands the next key or gamepad control to the window; Esc or F1 clears the binding (or skips it, in SET KEYS).

What retroZ changes in the windows, and why, is in [divergences.md](divergences.md).

## Quirks reproduced on purpose

- NASM substitutes macro arguments as text, so `DrawGUIWinBox x+1, …` computes widths like `x2-x-1+1+1`. Widget rectangles in `src/gui/Window.cpp` are the expanded results.
- The pointer's shadow falls at (+8, +10) over the backdrop but (+3, +4) over grey and the menu bar and (+5, +7) over windows.
- In the reset dialog, NO from the keyboard reopens the menu; NO from the mouse doesn't.
- Window icons shift colors by `GUIWincoladd` even in the front window (indices above 189 drop by one).
- ZSNES drew a few snowflakes before they start moving; so does retroZ.

## Movie options comparison

The ZSNES 1.51 SDL window was captured at 256×224 in 16-bit X11 mode over retroZ's
original SNES test cartridge. The retroZ figure is the regression image used by
the test suite. The tabs, slot numbers, start choices, main controls, chapter controls,
counter and status follow the positions in the original window.

| ZSNES 1.51 SDL | retroZ |
| --- | --- |
| ![ZSNES 1.51 Movie Options](movie-options-1.51.png) | ![retroZ Movie Options](../../tests/golden/window_movie_controls.png) |

The other windows still need the comparisons from plan.md E2.1. The background
effects use retroZ's own random numbers, so captured frames show different particles.
