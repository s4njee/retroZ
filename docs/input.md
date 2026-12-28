# Default controls

Player 1 uses the arrow keys for the D-pad, Enter for Start and Right Shift for Select on systems with those buttons. On a gamepad, use the D-pad, Start and Back. Gamepads are assigned to player slots in connection order.

| System | Button | Keyboard | Gamepad by position |
|---|---|---|---|
| NES, SNES, GB, GBC, GBA, DS | A / B | X / Z | East / South |
| SNES, DS | X / Y | S / A | North / West |
| SNES, GBA, DS | L / R | D / C | Left / right shoulder |

The core can use extra RetroPad buttons for features such as changing the Game Boy palette or NES turbo. CONFIG → INPUT shows the controls available for the current game. Point at a binding to see the core’s description. Click the box and press a key or gamepad control to rebind it, or press Esc to clear it.

Edit bindings with no game loaded to change the shared defaults in `retroz.cfg`. While a game is loaded, changes apply to its system and are saved in `systems/<system>.cfg` in the data directory. Enable **GAME SPECIFIC** to save bindings just for the current game. Those bindings are restored when you load that game again, including from the recent-games list.

For SNES, the default layout follows ZSNES 1.51. [ZSNES keyboard reference](zsnes-reference/input.md)

## Sega

Genesis / Mega Drive, Sega CD and 32X share the same pad layout.

| Sega button | Keyboard (player 1) | Gamepad by position |
|---|---|---|
| A / B / C | A / Z / X | West / South / East |
| X / Y / Z | D / S / C | Left shoulder / North / Right shoulder |
| Start / Mode | Enter / Right Shift | Start / Back |

The default is a three-button pad. To use a six-button pad for one title, open CONFIG → INPUT
and turn on **GAME SPECIFIC**, then choose **6 BUTTON PAD** for the player in CONFIG → DEVICES.
Choose **3 BUTTON PAD** for titles that have trouble with six buttons. With GAME SPECIFIC off,
changes in DEVICES apply to the system. On 32X, **CORE DEFAULT** follows PicoDrive's input option.

Master System and Game Gear use Z / X (gamepad South / East) for buttons 1 / 2.
Enter or Start pauses the Master System and presses Start on the Game Gear.

## PC Engine and TurboGrafx-16

| PC Engine button | Keyboard (player 1) | Gamepad by position |
|---|---|---|
| I / II | X / Z | East / South |
| III / IV / V / VI | A / S / D / C | West / North / Left shoulder / Right shoulder |
| Run / Select | Enter / Right Shift | Start / Back |
| Switch pad mode | Q (L2 under INPUT → MORE KEYS) | Left trigger |

In CONFIG → CORE OPTS, set **Default Joypad Type** for each player to **2 Buttons** or
**6 Buttons**. **Multitap 5-port Controller** is enabled by default. Enable **Show Advanced
Input/Turbo Settings** to change it, then use INPUT's five player tabs to bind the players.

## Neo Geo Pocket, WonderSwan and Virtual Boy

Neo Geo Pocket uses Z and X for A and B, and Enter for Option. On a controller they are
South, East and Start.

WonderSwan's active cursor pad uses the arrows or left D-pad. With **Display Rotation**
set to **Manual**, Right Shift or Back turns the display. **Rotate Button Mappings**
defaults to **Auto**, so the same directions still move the way the screen faces.
A cartridge flagged for portrait starts in **Portrait** unless you already chose a
rotation. In portrait mode the second cursor pad uses the face buttons and A/B move to
the shoulder buttons. The landscape layout uses Z/X for B/A and the shoulders and
triggers for the second cursor pad. Q/W are the trigger keys under **MORE KEYS**.

Virtual Boy uses the main D-pad and right analog stick for its two D-pads, Z/X for
B/A and D/C for L/R. **MORE KEYS** also lets you bind the right D-pad to digital buttons.
**CORE OPTS** has **3D Mode** with anaglyph and other modes, **Anaglyph Preset** for
lens colors and **Color Mode** with black and red.

## Atari

- **2600** uses Z or South to fire, Right Shift or Back for Select and Enter or Start for
  Reset. Controller types for paddles and specialty controllers are in **DEVICES**.
- **7800** uses Z/X or South/East for buttons 1 and 2. Right Shift or Back is Select,
  Enter or Start is Pause, and S or North is the console's Reset button.
- **Lynx** uses Z/X or South/East for B/A, D/C or the shoulder buttons for Option 1/2,
  and Enter or Start for Pause. The core reads a Lynx cartridge's orientation and updates
  both display and D-pad. Right Shift or Back cycles rotation during play.

ProSystem and Handy start with their built-in boot behavior. To use original Atari
firmware, put your own `7800 BIOS (U).rom`, `7800 BIOS (E).rom` or `lynxboot.img` in the
BIOS folder. **CONFIG → BIOS** shows their status.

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
| L3 | Left stick click | Microphone: the game hears yours while this is held |
| R3 | Right stick click | Next screen layout |

**Microphone.** retroZ listens to the system's default microphone, and only while the core asks
for it: with melonDS DS's usual settings, while L3 is held. It stops while the game is paused or
the GUI is open. macOS asks for permission the first time; if you refuse, games hear silence.
CONFIG → CORE OPTS can make L3 a switch, or replace the microphone with blowing, noise or
silence. Without a microphone, blowing is the one to pick.

On the keyboard they're on CONFIG → INPUT's MORE KEYS page: L2 is Q and R2 is W for player 1,
and L3 and R3 start unbound. The screen layout can always be changed in CONFIG → CORE OPTS.

## GameCube and Wii

**GameCube controller.** Dolphin maps the GameCube pad onto a gamepad by position:

| GameCube | Gamepad | Keyboard (player 1) |
|---|---|---|
| Main stick | Left stick | Arrow keys (they also press the D-pad) |
| C-stick | Right stick | I, K, J, L |
| A / B / X / Y | South / west / east / north, as the core maps them | X / Z / S / A |
| Z | Right shoulder | C |
| L / R triggers | Left / right trigger, analog; a full pull clicks | Q / W (a full pull) |
| Start | Start | Enter |
| D-pad | D-pad | Arrow keys |

CONFIG → INPUT opens on its MORE KEYS page for a GameCube game, where the triggers and C-stick can
be rebound; pointing at a box shows Dolphin's name for it. Rumble reaches gamepads that have it.

**Choosing controllers.** CONFIG → DEVICES lists what Dolphin offers for each port: for a Wii
game, the Wii Remote upright or sideways, with a Nunchuk, Classic Controller or MotionPlus, or a
GameCube controller; for a GameCube game, the GameCube controller. Each port can also be set to
None. A choice applies at once and is saved for the system. Dolphin's own "Device" option (CORE
OPTS → WiiMote) can force one device on every Wii port; it's "Set per port" by default, which
leaves the choice to DEVICES.

**The Wii Remote's pointer.** By default the right stick moves it (Dolphin's "Wiimote IR Mode").
Set that option in CORE OPTS to "Mouse controls pointer" to aim with the mouse over the picture,
for player 1. Shake is R2 (or the middle mouse button), tilt is on the left stick for an upright
Wii Remote, and a gamepad with a motion sensor moves the remote too. The other buttons follow Dolphin's mappings for each layout; point at a box in
CONFIG → INPUT to see what it does. Real Wii Remotes aren't supported.

## Wii U

**Buttons.** Cemu maps the Wii U GamePad by the buttons' names, as on a SNES pad: A is the right
button and B the bottom one. Start is + and Select is −; L2 and R2 are ZL and ZR.

**The GamePad's screen.** The game's TV picture is shown by default. CONFIG → CORE OPTS chooses
another layout for it: the GamePad's picture alone, both side by side, one above the other, or the
GamePad's in a corner of the TV's. It also chooses the buttons that switch between two of them
while you play, which are L, R, L2, R2, L3 and R3 together by default. The mouse touches the
GamePad's screen wherever that is shown.
