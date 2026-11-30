# Default controls

Player 1 uses the arrow keys for the D-pad, Enter for Start and Right Shift for Select on all five systems. On a gamepad, use the D-pad, Start and Back. Gamepads are assigned to player slots in connection order.

| System | Button | Keyboard | Gamepad by position |
|---|---|---|---|
| NES, SNES, GB, GBC, GBA | A / B | X / Z | East / South |
| SNES | X / Y | S / A | North / West |
| SNES, GBA | L / R | D / C | Left / right shoulder |

The core can use extra RetroPad buttons for features such as changing the Game Boy palette or NES turbo. CONFIG → INPUT shows the controls available for the current game. Point at a binding to see the core’s description. Click the box and press a key or gamepad control to rebind it, or press Esc to clear it.

Edit bindings with no game loaded to change the shared defaults in `retroz.cfg`. While a game is loaded, changes apply to its system and are saved in `systems/<system>.cfg` in the data directory. Enable **GAME SPECIFIC** to save bindings just for the current game. Those bindings are restored when you load that game again, including from the recent-games list.

For SNES, the default layout follows ZSNES 1.51. [ZSNES keyboard reference](zsnes-reference/input.md)
