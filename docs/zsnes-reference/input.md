# ZSNES default input

Status: **verified against the ZSNES 1.51 source** (`src/input.psr`, the default config, at the commit recorded in [assets/zsnes/PROVENANCE.md](../../assets/zsnes/PROVENANCE.md)). retroZ's defaults live in `src/input/InputManager.cpp` (`defaultKeyboardBindings`).

## Player 1 keyboard

ZSNES stores keys as DOS scan codes; the SDL and Windows builds only change the arrow keys' codes.

| SNES button | Key | ZSNES setting | Scan code |
|---|---|---|---|
| Up / Down / Left / Right | Arrow keys | `pl1upk` … `pl1rightk` | 72/80/75/77 (DOS), 200/208/203/205 (Windows), 90/96/92/94 (SDL) |
| Start | Enter | `pl1startk` | 28 |
| Select | Right Shift | `pl1selk` | 54 |
| A | X | `pl1Ak` | 45 |
| B | Z | `pl1Bk` | 44 |
| X | S | `pl1Xk` | 31 |
| Y | A | `pl1Yk` | 30 |
| L | D | `pl1Lk` | 32 |
| R | C | `pl1Rk` | 46 |

Turbo and diagonal keys (`pl1Atk`, `pl1ULk`, …) are unbound by default.

## Player 2

Unplugged (`pl2contrl db 0`) with every key unbound. retroZ gives player 2 a gamepad when one is connected and no keyboard layout, which matches.

## GUI navigation

| Key | Action |
|---|---|
| Esc | In a game: open the GUI. In the GUI: close the front window, or resume the game when nothing is open |
| Arrows (and keypad 8/2/4/6) | Move through menus; Left/Right switch menus |
| Enter | Choose the highlighted item |
| G, C, H, N, M, R | Open GAME, CONFIG, CHEAT, NETPLAY, MISC, or the recent-games list (while a menu is open) |
| X | Close the menu |
| Item letters | Highlight an item without choosing it (GAME: L, E, S, O, P, Q; CONFIG: I, D, F, O, V, S, P, A, E; CHEAT: A, B, S; MISC: K, U, O, E, S, A; recent games: 1–0, F, L) |

ZSNES could also drive the GUI from player 1's pad (`JoyPad1Move`, off by default). retroZ turns that on and uses ZSNES's mapping: d-pad to move, A (east) for Enter, B (south) for Esc, L/R for Page Up/Down.

## Still to add

- Hotkeys (savestates, fast-forward, etc.) arrive in M5.
