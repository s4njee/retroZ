# retroZ on Steam Deck

Install retroZ in Desktop Mode, then open Steam and choose **Games → Add a Non-Steam
Game to My Library**. Select retroZ. For an AppImage, browse to the executable file.
Add `--game-mode` to the shortcut's launch options. If those options already include
a Flatpak app ID, put the flag after the ID. Game Mode sets fullscreen and integer
scaling. The built-in display uses 1280×800.

## Controller layout

Open the shortcut in Game Mode, select its controller icon and start from Steam's
**Gamepad with Mouse Trackpad** template. Keep the sticks, triggers, face buttons and
D-pad as gamepad controls. Use these additional bindings:

| Deck control | Steam Input output | retroZ action |
| --- | --- | --- |
| Right trackpad | As Mouse | Classic menu pointer |
| Right trackpad click | Left Mouse Click | Select |
| L4 | Escape | Classic menu / back |
| R4 | F2 | Save state |
| R5 | F4 | Load state |
| L5 | F3 | Pick state slot |

Save the layout from the controller settings. In retroZ, use **CONFIG → INPUT** to
bind player 1 to the Deck pad. **STEAM + X** opens the Deck's on-screen keyboard.
[Steam Deck controller and keyboard help](https://help.steampowered.com/en/faqs/view/69E3-14AF-9764-4C28)

## Library artwork

Set these files in the shortcut's **Properties → Customization** in Desktop Mode:

| Artwork | File |
| --- | --- |
| Cover | [cover.png](cover.png) |
| Wide cover | [wide-cover.png](wide-cover.png) |
| Background | [background.png](background.png) |
| Logo | [logo.png](logo.png) |

The artwork uses retroZ's app icon and IBM Plex Sans. Its sizes follow the
[Steamworks library artwork specification](https://partner.steamgames.com/doc/store/assets/libraryassets).

## Deck verification

In Game Mode, launch a game, save and load a state with the rear buttons, and open
and close the Steam overlay. Open a text field, type with **STEAM + X**, then suspend
with a game playing and resume. Check that audio and the controller recover. After
the first-launch gamepad story (Q5), repeat on a clean profile from boot to save state.
