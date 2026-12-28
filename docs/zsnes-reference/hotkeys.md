# In-game shortcuts

ZSNES 1.51's shortcuts and what they do in retroZ, checked against its source: the defaults come from `cfg.psr`, the behavior from `vcache.asm` (`cachevideo`) and `cpu/execute.asm`. Change any of them in the window named in the last column; the `retroz.cfg` key is under `[hotkeys]`.

A shortcut fires once each time its key or button goes down. Keys held while the GUI was open don't fire when the game resumes.

## Savestates (SAVE OPTIONS)

| Shortcut | ZSNES default | What it does | Message | Key |
|---|---|---|---|---|
| Save state | F2 | Saves the current slot (the next one with AUTO INCREMENT SAVE SLOT) | STATE 0 SAVED. | `save_state` |
| Select state | F3 | Opens the slot picker over the paused game: 1–0 pick a slot, Left/Right move, Up/Down change the slot level, Enter or Esc close it | | `pick_state` |
| Load state | F4 | Loads the current slot; pauses with PAUSE AFTER LOADING | STATE 0 LOADED. | `load_state` |
| Slot 0–9 | none | Picks that slot on the current slot level | STATE SLOT 05 SELECTED | `slot0`–`slot9` |
| Slot up / down | none | The next or previous of all 100 slots, wrapping | STATE SLOT 06 SELECTED | `slot_up`, `slot_down` |
| Rewind | none | Goes back to the last rewind point; pressed again within the interval, one further. States are only kept while this is bound | | `rewind` |

## Speed (SPEED OPTIONS)

| Shortcut | ZSNES default | What it does | Key |
|---|---|---|---|
| Fast forward | ` | While held (or toggled with TOGGLED FFWD/SLWDWN): FASTFWD RATIO + 2 frames per frame shown, sound off | `fast_forward` |
| Slow down | none | While held (or toggled): each frame shown SLOWDWN RATIO + 2 times, sound off | `slow_down` |
| + / − emu speed | none | EMU SPEED one step up or down (/30 to ×30; 29 is normal) | `speed_up`, `speed_down` |
| Reset speed | none | EMU SPEED back to normal | `reset_speed` |
| + / − frame rate | none | FRAME RATE up or down, with ZSNES's "FRAME SKIP SET TO 1" or "AUTO FRAMERATE ENABLED" (retroZ still draws every frame) | `frame_rate_up`, `frame_rate_down` |
| Pause game | P | Pauses or resumes; sound off while paused | `pause` |
| Incr frame | none | Pauses the game, then runs one frame per press | `frame_advance` |

## Discs (GAME → DISC, retroZ)

| Shortcut | Default | What it does | Message | Key |
|---|---|---|---|---|
| Open/close tray | none | Opens or closes the disc tray | DISC TRAY OPEN. | `disc_eject` |
| Next / previous disc | none | Inserts the next or previous disc, opening and closing the tray around it if it was closed | DISC 2 OF 3 INSERTED. | `disc_next`, `disc_previous` |

## MISC KEYS

| Shortcut | ZSNES default | What it does | Message | Key |
|---|---|---|---|---|
| Quick load | none | Opens the GUI with LOAD GAME | | `quick_load` |
| Quick reset | none | Resets the game without asking | | `quick_reset` |
| Quick exit | none | Quits | | `quick_exit` |
| Snapshot | none | Saves the core's picture as `<game>_00000.png` (or `.bmp`) in the SNAPSHOTS folder | SNAPSHOT SAVED. (retroZ only) | `snapshot` |
| Show FPS | none | Turns the frame counter on or off (with AUTO FRAME RATE on, as in ZSNES) | | `show_fps` |
| Clock | none | Turns the clock on or off | | `clock` |
| Volume up / down | none | VOLUME LEVEL one step up or down | VOLUME LEVEL : 75 | `volume_up`, `volume_down` |
| Use player 1/2 with 3/4 | none | Turns USE PL3/4 AS PL1/2 on or off | USE PLAYER 1/2 with 3/4 ON | `swap_players` |
| Panic | 6 | Back to normal speed, with fast forward and slow down off | ALL SWITCHES NORMAL | `panic` |
| BG1–4, OBJ | 1–5 | Kept; nothing (the core does the rendering) | | `bg1`–`bg4`, `obj` |
| Sound channels 1–8 | F5–F12 | Kept; nothing (the core does the sound) | | `channel1`–`channel8` |
| New gfx engine, BG window, offset mode | 8, 9, 0 | Greyed out | | `new_gfx`, `bg_window`, `offset_mode` |
| Chat, save SPC | T, none | Greyed out | | `chat`, `save_spc` |
| Display battery | none | Requires core support | | `battery` |
| Gamma up / down | none | Adjusts the video image from level 0 through 15 | | `gamma_up`, `gamma_down` |
| Game focus (retroZ) | Scroll Lock | Gives the whole keyboard to the core, for computer systems. Until it is pressed again no other shortcut works (gamepad ones, Esc and the fullscreen key included), and keys bound to a player's controls don't press them | GAME FOCUS ON. SCR TURNS IT OFF. | `game_focus` |

A core gets key events only while GAME FOCUS is on. On a Mac, F14 is Scroll Lock; a keyboard without either needs another key bound first.

ZSNES's F1 menu and the Esc GUI aren't shortcuts in this sense: Esc opens the GUI as before. F1 does nothing yet.

## Gamepads

Any shortcut can be bound to a gamepad button or stick direction. To keep pad buttons for the game, set `enable_button` under `[hotkeys]` in `retroz.cfg` to a button (for example `pad 0 button 8`): pad shortcuts then work only while it is held.
