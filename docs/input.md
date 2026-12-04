# Default controls

Player 1 uses the arrow keys for the D-pad, Enter for Start and Right Shift for Select on every system. On a gamepad, use the D-pad, Start and Back. Gamepads are assigned to player slots in connection order.

| System | Button | Keyboard | Gamepad by position |
|---|---|---|---|
| NES, SNES, GB, GBC, GBA, DS | A / B | X / Z | East / South |
| SNES, DS | X / Y | S / A | North / West |
| SNES, GBA, DS | L / R | D / C | Left / right shoulder |

The core can use extra RetroPad buttons for features such as changing the Game Boy palette or NES turbo. CONFIG → INPUT shows the controls available for the current game. Point at a binding to see the core’s description. Click the box and press a key or gamepad control to rebind it, or press Esc to clear it.

Edit bindings with no game loaded to change the shared defaults in `retroz.cfg`. While a game is loaded, changes apply to its system and are saved in `systems/<system>.cfg` in the data directory. Enable **GAME SPECIFIC** to save bindings just for the current game. Those bindings are restored when you load that game again, including from the recent-games list.

For SNES, the default layout follows ZSNES 1.51. [ZSNES keyboard reference](zsnes-reference/input.md)

## Nintendo DS

**Touchscreen.** In game, the mouse over the bottom screen is the stylus: hold the left button
to touch (the right one with GUI OPTIONS → SWAP L/R MBUTTONS). retroZ passes the mouse to the core
as libretro's pointer, mapped across the whole picture, and melonDS DS works out which screen it
is on for the layout in use; it draws a small cursor where the stylus is. With a gamepad, the
right stick moves that cursor and R2 touches.

**Extra buttons.** melonDS DS also uses these RetroPad buttons, which a gamepad has:

| RetroPad | Gamepad | melonDS DS |
|---|---|---|
| L2 | Left trigger | Speeds up or slows the stick cursor; held, Y closes the lid |
| R2 | Right trigger | Touches at the stick cursor |
| L3 | Left stick click | Microphone (silence: retroZ doesn't pass a microphone through yet) |
| R3 | Right stick click | Next screen layout |

The INPUT window has ZSNES's twelve buttons, so these four have no keyboard binding yet. The
screen layout can always be changed in CONFIG → CORE OPTS.
