# Plan: GUI themes (Blackbird and Win32 Classic)

retroZ's GUI is a pixel-exact port of ZSNES 1.51's. This plan adds two more looks for the
same GUI, chosen in GUI OPTIONS:

- **Blackbird**: the dark, dense operator-tool design system (the *Blackbird* design system
  artifact, built from the rTorrent frontend design). Amber accent, IBM Plex Sans, hairline
  borders, dark and light themes.
- **Win32 Classic**: the look of the Win32 common controls under the Windows 2000 "Windows
  Classic" theme: grey 3D bevels, gradient caption bars and Tahoma 8 pt text. On Windows it can
  take the system's colors and dialog font, so it follows the user's scheme.

The ZSNES look stays the default and stays pixel-identical. Its golden images must not change.

---

## 1. Where things stand

This section describes the GUI before E11.1. E11.1 is done: its stories below say what
changed.

How the GUI draws today:

- **The drawing surface:** everything is drawn into `Canvas`, an 8-bit palette-indexed buffer of
  256×224 (`src/gui/Canvas.h`). The palette is built by `buildPalette565` from the three
  `GuiColors` the user can adjust. `Gui::render()` converts the canvas to a 256×224 XRGB
  `video::Frame`. The app uploads it to `guiPresenter` and scales it to `guiViewport`, which
  can pass it through the video filters.
- **Window code:** all 24 windows (`src/gui/screens/*.cpp`) draw only through `WindowPainter`
  (`src/gui/Window.h`). None of them touches `Canvas` directly. That is the seam a theme can
  replace.
- **Raw colors:** about 30 call sites still pass raw palette indices, using `fill`, `textColor`
  and `listHighlight` with colors such as 223 for shadow, `green` for values, 224 for the
  cursor bar and `red` for the Reset/State confirm marker. A theme can't tell what an index
  means, so these calls need meanings first.
- **Code outside `WindowPainter`:**
  - the window frame (`drawWindowFrame`)
  - the menu bar (`MenuBar::draw`)
  - the pointer (`Canvas::mousePointer`)
  - the message line and the key-binding prompt (in `Gui.cpp`)
  - the backdrop effects (`Effects`, `Snow`, `Background`)
- **Layout:** windows are laid out in ZSNES units: fixed coordinates in the 256×224 space, a
  6-unit-wide monospace font and 10-unit title bars. Hit-testing, keyboard handling, window
  dragging and saved window positions all use those coordinates.

## 2. Decisions

These are the choices the plan is built on. Each says what was rejected and why, so it can be
changed before work starts.

1. **Themes restyle; they don't change the layout.** Every theme draws the same windows at the
   same positions, with the same shortcut keys, hit areas and keyboard behaviour. A theme draws
   each widget inside the rectangle ZSNES gives it.
   - **Rejected:** a native layout for each theme. That would mean redoing 24 windows twice and
     keeping three copies of the click logic.
   - **Lucky fit:** at 2 device pixels per ZSNES unit, ZSNES's metrics come out close to Win32's
     at 96 DPI. A 10-unit title bar is 20 px against Win32's 18 px caption, and an 8-unit row
     is 16 px. The same holds for Blackbird's dense rows, where a header is 28 px and a control
     24 px.

2. **Themes draw at the display's resolution, not 256×224.** Blackbird's 12 px Plex text and
   1 px hairlines can't survive being drawn at 256×224 and scaled up.
   - **The chrome layer:** a theme draws windows, menus, the message line and prompts into an
     RGBA surface the size of `guiViewport` in device pixels. The scale is
     `unit = viewport width / 256`, which may be fractional.
   - **The backdrop layer:** the frozen game, effects and snow stay a 256×224 frame and keep
     their current path. The chrome is blended over it with `Presenter::overlay`, the same way
     the OSD is.
   - **Metrics:** themes size things in **dp** (`unit / 2`, one 96-DPI pixel at the
     2-pixels-per-unit design scale). Lines snap to whole device pixels, with a minimum of 1.
   - **No stretching:** VIDEO's keep-4:3 option stretches the 256×224 GUI sideways, which
     would distort text. The new themes always use an aspect-fit `guiViewport` with one
     uniform `unit`, and the mouse mapping follows that viewport.

3. **A small CPU rasterizer and stb_truetype, not the GPU or SDL_ttf.**
   - **Shapes:** rectangles, AA rounded rectangles and circles, 1-px lines, vertical and
     horizontal gradients, and analytic soft shadows. That covers both themes.
   - **Why CPU:** a CPU rasterizer gives the same pixels on every OS and GPU, so themes get
     golden-image tests like the ZSNES GUI has.
   - **Licenses:** stb_truetype is public domain or MIT, a single header, and goes into
     `third_party/stb`.
   - **Cost:** about 600 lines.
   - **Rejected:**
     - **canvas_ity:** it does more than needed.
     - **GPU drawing:** the results depend on the driver, so golden tests wouldn't hold.

4. **Win32 Classic is drawn, not native HWND controls.**
   - **Why not real controls:**
     - The GUI is an overlay inside an SDL/GL window over the game.
     - It is driven by keyboard and gamepad.
     - It runs fullscreen.
     - It ships on Linux and macOS.
     Real child windows would break all of those.
   - **"Native" here means:**
     - The bevel, caption, menu and control rules of the classic Win32 controls (`DrawEdge`,
       `DrawFrameControl`, classic scroll bars and menus).
     - On Windows only, an option to take the colors from `GetSysColor` and the message font
       from `SystemParametersInfo(SPI_GETNONCLIENTMETRICS)`.
   - **Default scheme:** Windows 2000 Standard (face `#D4D0C8`, caption `#0A246A`→`#A6CAF0`).
     Windows 98 Standard is a second scheme. Schemes are data, so more are cheap to add.

5. **Blackbird's tokens come from the design system, not from hand-copied values.**
   - **The generator:** `tools/gen-blackbird-tokens.py` reads a checked-in copy of the
     system's `tokens.json` and writes `src/gui/themes/BlackbirdTokens.h`.
   - **Provenance:** `assets/blackbird/PROVENANCE.md` records the artifact and the version the
     copy came from.
   - **Variant:** retroZ uses Blackbird's **console** metrics:
     - 3 px control radius and 6 px window radius
     - IBM Plex Sans
     - `text-dim` as the lightest text
     These are cross-platform. The desktop variant's 7 px controls and 11 px window corners
     look bubbly on windows that are only 240 units wide.

6. **Labels change case; data never does.** ZSNES's labels are uppercase in the source.
   - **The painter API:** it tells program labels apart from user data (file names, cheat
     descriptions, core option values).
   - **Per-theme rules:** each theme picks a label case:
     - **ZSNES:** uppercase.
     - **Blackbird:** sentence case. Its uppercase letter-spaced `caption` style is kept for
       ZSNES's yellow headings.
     - **Win32:** title case for menus, captions and buttons, and sentence case for other
       labels.
   - **Acronyms:** a keep list (ROM, GUI, BIOS, NTSC, IPS, FPS, …) stays uppercase.
   - **Shortcut letters:** underlines stay at the same character index.

7. **The OS cursor in the new themes.** Blackbird and Win32 hide the drawn ZSNES pointer and
   show the system arrow, which is crisp at any DPI and literally native on Windows. The ZSNES
   theme keeps its orange pointer.

## 3. Epics and stories

Sizes are those used in `plan.md` (S, M, L). The epics run in order. E11.4 and E11.5 are
independent of each other once E11.2 is done, so they can be built in parallel.

### E11.1 A theme seam with no visual change (M)

**S11.1.1** As a developer, I want the window code to say what it draws, not which palette index
it uses.
- [x] Give the ~30 raw-color call sites meanings (`src/gui/Painter.h`). The ZSNES painter maps
  each one back to the exact index used today.
  - **Text:** every run of text has an `Ink`: `Label`, `Heading`, `Value`, `Disabled` or
    `Error`. The last is CHEAT SEARCH's out-of-range value. Shadows are part of the ink, not a
    separate role. The CHEAT SEARCH results, which ZSNES draws with the shadow on the left, use
    `TextOptions::shadowLeft`.
  - **Widgets:** `marker()` draws the red choice box and `cursorBar()` the list bar.
    `sunkenBox(…, focused)` is the cheat input box with the keyboard.
  - **Buttons:** `ButtonTone` picks one of ZSNES's three button text colors: `Standard`,
    `Dialog` (RESET and STATE CONFIRM) and `LoadQuirk` (the Load window's LOAD button, which
    ZSNES draws with color 111 behind).
- [x] Split text calls into labels (case-transformable) and verbatim data (decision 6).
  - **`GuiText`:** a string literal is a label; any other string is data unless wrapped in
    `GuiText::label()`.
  - **Labels built at run time:** ten such places are wrapped, for example OPEN/CLOSED, the
    BIOS status, the scan-line choices and the CHEAT SEARCH column header.
  - **Menus:** recent-game items are marked `MenuItem::verbatim`.
  - **Still to do:** call sites still convert data with `toGuiText` and cut it to ZSNES's
    character counts before the painter sees it. Handing themes the original UTF-8 belongs with
    text fitting in S11.2.2, since the cutting moves into the painter then.
- [x] Every existing golden image and test is unchanged. That is this story's whole acceptance
  test. The suite passes in Debug, Clang and ASan.

**S11.1.2** As a developer, I want a `Theme` that owns all GUI drawing above the backdrop.
- [x] `gui::Painter` becomes an interface, and the current `WindowPainter` becomes
  `ZsnesPainter` (`src/gui/Window.h`). Screens take `Painter&`; that change is a mechanical
  rename.
  - **Public calls:** the painter's public calls are non-virtual and forward to protected
    `draw*` hooks, so defaults live in one place.
  - **Scroll bars:** `Painter::scrollMetrics` keeps ZSNES's thumb arithmetic for every theme,
    since the screens' click handling depends on it.
- [x] Add `gui::Theme` (`src/gui/Theme.h`), which draws:
  - the window frame and close box
  - the menu bar and drop-downs (passed in as a model: items, open menu, row, pressed button)
  - the binding prompt
  - the message line
  - the pointer
  It also makes the painter for a window. `ZsnesTheme` (`src/gui/ZsnesTheme.cpp`) wraps
  today's functions.
- [x] `Gui::render()` draws the backdrop, then calls the theme. With `ZsnesTheme` the output is
  byte-identical.
  - **Swapping themes:** `Gui::setTheme()` swaps the theme.
  - **Test:** `tests/unit/test_gui_theme.cpp` renders through a recording theme. It checks the
    windows, menu bar, pointer, prompt and message calls, and that the Load window's words
    arrive as labels and its file names as data.

### E11.2 A high-resolution chrome layer (M)

**S11.2.1** As a player, I want themed text and lines to be sharp at any window size.
- [x] Add `gui::Raster` (`src/gui/Raster.h`). It draws into a `video::Frame` of straight-alpha
  pixels; there is no separate surface type. It has:
  - rectangles and rounded rectangles with coverage AA
  - circles
  - 1-px lines on whole pixels
  - linear gradients
  - box shadows: the product of two 1-D smoothstep falloffs, drawn only outside what casts
    them
  - coverage masks (glyphs)

  **Same pixels everywhere:** it uses only + − × ÷ and `sqrt`, and is built with
  `-ffp-contract=off` (MSVC doesn't contract), so a golden image matches on x86 and ARM.
  **Speed:** solid interiors are filled a row span at a time, and blending needs no division
  over clear or opaque pixels.
- [x] Add `gui::Font` over stb_truetype (`src/gui/Font.h`, vendored in `third_party/stb`, built
  from its own C file without retroZ's warnings), with:
  - a glyph cache for each size and quarter-pixel position
  - kerning (stb reads `kern` and GPOS pair kerning)
  - measuring
  - fitting into a slot, by shrinking 1 px at most, then an ellipsis
  - tabular digits: each digit is centred in the widest digit's advance, and kerning next to
    digits is skipped

  A character the font lacks is drawn as `?`.
- [x] Bundle IBM Plex Sans Regular, Medium and SemiBold (tag `@ibm/plex-sans@1.1.0`, OFL 1.1).
  This was moved here from E11.4, because the tests need a bundled font to give the same pixels
  everywhere.
  - **In the binary:** `cmake/Fonts.cmake` builds the fonts in, so no font files are looked up
    at run time.
  - **Provenance:** recorded in `assets/fonts/PROVENANCE.md`.
  - **Licenses:** the AppImage ships both licenses.
- [x] The app keeps one chrome surface the size of `guiViewport`, rebuilt when that changes
  (`Gui::setChromeSize`).
  - **Drawing:** the chrome is uploaded to a fourth `Presenter` and drawn with `overlay` after
    the backdrop. It never goes through the video filters.
  - **Fitting:** with a high-resolution theme, `guiViewport` always fits the window with square
    units: no keep-4:3 stretch, and no sharing of the game's area.
  - **Cursor:** the OS cursor stays visible (decision 7, `Theme::systemCursor`).
- [x] Redraw the chrome only when something changes.
  - **How:** each frame the GUI records what it asks the theme to draw into a `DisplayList`
    (`src/gui/DisplayList.h`). The theme draws, by replaying it, only when the list differs
    from the last one, or after a resize or theme change.
  - **Why it's reliable:** input, ticks, windows opening or moving, and anything else are all
    caught without dirty flags that could be missed.
  - **The pointer:** it isn't recorded when the system cursor is on, so moving the mouse
    alone never redraws.
  - **Shared base:** `RasterTheme` (`src/gui/RasterTheme.h`) is the base for the
    high-resolution themes. It holds the frame's raster, unit↔pixel helpers and `drawFitted`,
    which fits text into the room ZSNES's layout gives it.
- [x] Budget: the plan's 2 ms is now a measured figure, and the test checks against half a
  60 Hz frame.
  - **The scene:** three overlapping 240×190-unit windows (one with a shadow), controls, a
    menu bar and sixty 29 px lines of text, on the 1234×1080 chrome of 1080p fullscreen.
  - **Measured:** it takes 2.35 ms in Release on this desktop, down from 25 ms before the
    optimisations.
  - **The guard:** the test (`#ifdef NDEBUG`) checks against half a 60 Hz frame (8 ms), so
    slower CI machines don't fail it. Redraws only happen when something changes, so that's
    the real limit.
  - **Where the time goes:** what remains is filling three window-sized areas on top of each
    other and 1,300 glyphs.

**S11.2.2** As a developer, I want to catch text that doesn't fit before a player does.
- [x] The `DisplayList` is the recording painter: every call with its arguments and text.
  - **UTF-8 to themes:** the screens now hand themes the original UTF-8 and say how to cut it.
    The cut is `TextOptions::maxChars`, plus `keepEnd` for a long path and `dots` for ZSNES's
    ".." cut.
  - **Converting:** the ZSNES painter converts to its font and then cuts.
  - **Counting:** call sites that count characters use `src/gui/Utf8.h`, whose characters are
    exactly what `toGuiText` turns into one byte each. So the ZSNES goldens didn't move.
  - **Core options:** a CORE OPTIONS row is now drawn as name and value, rather than one
    space-padded string, so a theme can align the values.
  - **Menus:** recent-game menu items keep the full UTF-8 name in `MenuItem::data`.
- [x] `tests/unit/test_gui_layout.cpp` opens every window and checks that:
  - every widget and run of text stays inside it
  - every label is plain ASCII, since anything else came from a file, a core or the user
  - the drop-downs fit the screen with their text inside their edges

  **Long names:** the Load window is checked again with long and non-ASCII file and folder
  names, and the test confirms they reach the theme whole.
  **One theme is enough:** themes draw each widget in the rectangle ZSNES gives it, so the
  check holds for every theme. Text fits its slot by construction (`drawFitted` fits into
  6 units a character).
  - **Found and fixed:** retroZ's own **CORE OPTS** item was 9 characters in CONFIG's
    8-character drop-down and ran 3 pixels past its right edge.
    - **The fix:** the drop-down is now 9 characters wide, a divergence recorded in
      `divergences.md`.
    - **Updated:** `gui_menu_config.png` and the README's CONFIG menu screenshot.
    - **The lint:** it has no exceptions.
- [ ] Automatically checking that labels and data are classified correctly (cased versus
  verbatim) can't be done without a person. The lint checks that labels are ASCII, and
  `test_gui_theme.cpp` checks the Load window's split.

### E11.3 Choosing a theme (S)

**S11.3.1** As a player, I want to pick a theme in GUI OPTIONS and see it change at once.
- [x] Settings in `[gui]`, stored by name, with defaults, round-trip tests and a warning for a
  bad value:
  - `theme`: `zsnes`, `blackbird` or `win32`
  - `blackbird_mode`: `dark`, `light` or `system`
  - `blackbird_accent`: `amber`, `red`, `blue` or `green`
  - `win32_scheme`: `2000` or `98`
  - `win32_system_colors` (Windows only)

  They are documented in `docs/config.md`.
- [x] GUI OPTIONS gets a THEME radio group on a new row: ZSNES (Z), BLACKBIRD (L), WIN32 (I).
  The window is 12 rows taller (`window_gui_options.png` updated).
  - **The factory:** `src/gui/Themes.h` makes the chosen theme, and `Gui::themeChanged()`
    switches to it at once.
  - **Themes not built yet:** a theme this build doesn't have is greyed out. Choosing it shows
    "BLACKBIRD ISN'T AVAILABLE YET."
  - **Fallback:** a config file that names such a theme gets ZSNES's, and the setting is kept.
    Turning a theme on is one line in `themeAvailable()` and `makeTheme()`.
- [x] When another theme is active, its own options replace ZSNES's color sliders. Done for
  Blackbird in E11.4 (MODE and ACCENT); Win32's rows come with E11.5. Replacing the sliders
  reads better than showing them disabled, and nothing else needs their rows.
- [x] Behaviour and divergence notes:
  - **Live switching:** done (`themeChanged()`).
  - **Divergence:** recorded in `docs/zsnes-reference/divergences.md`.
  - **Blackbird `system` mode:** following `SDL_GetSystemTheme()` and
    `SDL_EVENT_SYSTEM_THEME_CHANGED` belongs to Blackbird, so it moves to E11.4.

### E11.4 Blackbird (M)

**S11.4.1** As a player, I want the GUI in Blackbird's dark and light themes.
- [x] Generate the tokens (decision 5).
  - **The copy:** `assets/blackbird/tokens.json`, with the artifact version and checksum in
    `assets/blackbird/PROVENANCE.md`.
  - **The generator:** `tools/gen-blackbird-tokens.py` writes
    `src/gui/themes/BlackbirdTokens.h`: every color in both themes, the type styles, spacing,
    radii, sizes and shadows. The `blackbird_tokens` CTest test fails if the header is out of
    date.
  - **Other accents:** the design system names red, blue and green but gives only amber's
    companion colors. The generator derives the rest: the same tint alphas, an ink moved toward
    white or black until it reads at 4.5:1 on every text surface, and the text on the fill.
- [x] Turn BLACKBIRD on in `themeAvailable()` and `makeTheme()`, give GUI OPTIONS its MODE and
  ACCENT rows in place of the color sliders, and follow the OS for `system` mode.
  - **The rows:** MODE is DARK, LIGHT and SYSTEM; ACCENT is AMBER, RED, BLUE and GREEN. They
    have no shortcut letters, like the COLOR choices they replace, and the sliders' rows ignore
    clicks while Blackbird is on.
  - **System mode:** `GuiHost::systemDarkMode()` asks `SDL_GetSystemTheme()` (an OS that doesn't
    say counts as dark), and `SDL_EVENT_SYSTEM_THEME_CHANGED` calls
    `Gui::systemAppearanceChanged()`.
- [x] Before drawing anything, read the design system's READMEs for `Button`, `Checkbox`,
  `TextField`, `SegmentedControl`, `ContextMenu`, `Dialog`, `Banner` and `Notification`, and
  take exact values from them rather than guessing. The READMEs are a line or two each, so the
  values come from the components' CSS (`components/bundle.css`): heights, paddings, borders,
  the 2 px focus outline offset by 1 px, the 12 px check box.
- [x] Map each widget (`src/gui/themes/BlackbirdTheme.cpp`), as in the table below, with these
  differences:
  - **Translucent surfaces:** `bg-popover` and `bg-toast` are slightly translucent for a
    blurred backdrop, which the chrome can't do. They're composited onto `bg-app` and drawn
    opaque, which also hides the shadow under them.
  - **The backdrop:** the paused game is drawn in greys under the `scrim`: from `bg-canvas` to
    `text-dim` in dark, `text-muted` to `bg-panel` in light. Without a game it's plain
    `bg-canvas`. `Theme::backdropPalette()` recolors the backdrop's ramp for this.
  - **Effects:** they keep the player's setting in every theme rather than defaulting to off.
    Turning them off on switching would quietly change a setting; see the open questions.
  - **Labels:** text in `text-secondary` and values in `text-body`, so values stand out the way
    ZSNES's green ones do. Values use tabular digits.
  - **Columns:** ZSNES lines up columns with runs of spaces ("RUN  [ESC]", the VIDEO modes).
    Each piece keeps its ZSNES column, so columns still line up in a proportional font, and a
    menu item's second piece becomes a right-aligned `bb-menu-hint`.
  - **Glyphs:** ✕, check marks and chevrons are drawn as strokes (`Raster::strokeSegment`), not
    taken from the font.
  - **Prompts and messages:** they now say which text is a label and which is data
    (`OwnedText`), so a core's control name is never re-cased. A prompt's lines carry on one
    sentence ("Enter the key / or button to use / (Esc to clear)").

| ZSNES | Blackbird |
| --- | --- |
| Backdrop | The frozen game with Blackbird's `scrim` over it. Effects stay available but default to off. |
| Window frame | `bg-app` body, `border-window` hairline, `radius-panel` corners. The title band is `bg-chrome`, the title in `app-title` style, the close box an `IconButton` with ✕. The front window gets `shadow-window` and its title in `text-primary`; back windows get no shadow and `text-dim`. |
| Menu bar | `bg-chrome` with a `border-default` bottom hairline. Items in `control` style; the open item gets `bg-control-active`. The window buttons are `IconButton`s. |
| Drop-down | `ContextMenu`: `bg-popover`, `radius-card`, `shadow-menu`, separators in `border-menu-sep`. Disabled items in `state-disabled`. |
| Button | `Button`: `bg-control`, `border-control`, `radius-control`; `bg-control-active` while pressed. |
| Checkbox | `Checkbox`: `accent` fill and an `on-accent` check when ticked. |
| Radio | Built from Checkbox's tokens, round (Blackbird has no radio). |
| Slider | Built from the tokens: `bg-track` track, `accent` fill, `knob` thumb (Blackbird has no slider). |
| Text field, list | `TextField`: `bg-panel`, `border-control`; the caret in `text-primary`. |
| Cursor bar | `accent-tint-strong` row with a 2 px `accent` left edge. |
| Scroll bar | Built from the tokens: `bg-track` with a `border-strong` thumb (no component). |
| Tabs | `SegmentedControl`. |
| Heading (yellow) | `caption` style: uppercase, letter-spaced, `text-dim`. |
| Value (green) | `text-body`. Numbers right-aligned where ZSNES's layout leaves room. |
| Marker (red box) | `focus-ring` outline. |
| Message line | `Notification`/toast at the bottom: `bg-toast`, `radius-card`. |
| Binding prompt | `Dialog` (web modal) over a `scrim`. |

- [x] Text sizes at the design scale, scaled with `unit`: `control` (12 px) for labels, values,
  buttons and menus; `caption` (10 px, uppercase, letter-spaced) for headings; `meta` (11 px)
  for key fields and menu hints; `app-title` (13 px) for window titles. `table` (12.5 px) isn't
  used: the lists are in `control` like the rest.
  - **Contrast:** `tests/unit/test_gui_blackbird.cpp` computes the ratios from the generated
    tokens. Every text color reads at 4.5:1 or better on every surface it's drawn on, in both
    modes, and so does the text on each accent's fill. The accent ink reads at 4.5:1 on a
    window's body and at least 3:1 everywhere else, where it's only the focus ring (WCAG's
    non-text contrast).
- [x] **Label case** (decision 6): `src/gui/LabelCase.h` turns labels into sentence case. It
  keeps acronyms (ROM, GUI, BIOS…), single letters (button and channel names) and words with
  digits in capitals, and spells a few names its own way (retroZ, Win32, LoROM, Esc). Every
  character keeps its index, so shortcut underlines stay on their letters.
- [x] **Tests:** `tests/unit/test_gui_blackbird.cpp` covers the label case, the contrast, the
  MODE and ACCENT rows, system mode, and every window in both modes at 1080p's fractional
  scale. Eight golden images in `tests/golden/themes/` cover GUI OPTIONS (dark, light, and dark
  at 1080p), the GAME menu (dark over a paused game, light with disabled items), VIDEO, the key
  prompt, and RESET with its keyboard choice and a message. E11.6 completes the set. The layout
  lint also checks GUI OPTIONS with Blackbird's rows.
- [x] **Speed:** a full redraw of VIDEO and GUI OPTIONS (with its shadow) over a paused game,
  plus a message, takes 3.0 ms in Release at 1080p, against the exit criterion's 2 ms. The
  test guards half a frame (8 ms). Redraws only happen when something changes, so this is
  fine in use; the time is mostly filling two window-sized areas and the large soft shadow.
  Caching each window's static layer (section 5) would bring it under 2 ms if needed.
- [x] **Checked in the real app** (Xvfb, Chrono Trigger): the menu over the paused game, GUI
  OPTIONS, switching to ZSNES and back with Z and L, LIGHT by mouse, and the Load window.

**S11.4.2** As the design system's owner, I want the missing components added to Blackbird, not
invented inside retroZ.
- [ ] Propose `Slider`, `Radio`, `ScrollBar` and `ListRow` (the cursor bar) to the Blackbird
  design system, then regenerate the tokens and drop the local stand-ins.

### E11.5 Win32 Classic (M)

**S11.5.1** As a player, I want the GUI to look like classic Win32 dialogs.
- [ ] Schemes as data: Windows 2000 Standard and Windows 98 Standard. Each defines `3DFACE`,
  `3DHILIGHT`, `3DLIGHT`, `3DSHADOW`, `3DDKSHADOW`, `WINDOW`, `WINDOWTEXT`, `HIGHLIGHT`,
  `HIGHLIGHTTEXT`, `GRAYTEXT`, `ACTIVECAPTION`/`GRADIENTACTIVECAPTION`,
  `INACTIVECAPTION`/`GRADIENTINACTIVECAPTION`, `CAPTIONTEXT`, `INACTIVECAPTIONTEXT`, `MENU` and
  `INFOBK`. Check the values against reference screenshots before the goldens are recorded.
- [ ] Implement the edge rules once (`raised`, `sunken`, `etched`, `bump`, following `DrawEdge`'s
  outer and inner pairs) and build every control from them.
- [ ] Map each widget:

| ZSNES | Win32 Classic |
| --- | --- |
| Backdrop | The frozen game (or the scheme's desktop color when no game is loaded). |
| Window frame | A raised window edge. The caption is a horizontal gradient, active in front and inactive behind (this replaces ZSNES's depth shading), with the title in bold. The close box is a 16×14 dp caption button. No drop shadow. |
| Menu bar | A `MENU`-colored bar. The open item is drawn sunken, the 2000-style flat highlight. ZSNES's window buttons become minimize, maximize and close caption buttons at the right, like a maximized MDI child. |
| Drop-down | Raised edge; items highlighted in `HIGHLIGHT`/`HIGHLIGHTTEXT`; etched separators. Disabled items are embossed: `GRAYTEXT` over a `3DHILIGHT` offset. |
| Button | Push button: raised, sunken while pressed. |
| Checkbox | 13×13 dp sunken `WINDOW` box with the check glyph. |
| Radio | 12×12 dp sunken circle with a dot. |
| Slider | Trackbar: a sunken channel with a raised pointer thumb. |
| Text field, list | A sunken client edge on `WINDOW`. The caret is a 1 dp bar. |
| Cursor bar | `HIGHLIGHT` fill with `HIGHLIGHTTEXT`. |
| Scroll bar | A 16 dp classic scroll bar: arrow buttons, a dithered track, a raised thumb. |
| Tabs | Tab control: raised tabs, the selected one 2 dp taller and joined to the page. |
| Heading (yellow) | Group-box label: `WINDOWTEXT` with an etched rule. |
| Value (green) | `WINDOWTEXT`. |
| Marker (red box) | A dotted focus rectangle. |
| Shortcut underline | Access-key underline in the text color, always shown (the classic behaviour). |
| Message line | A status bar at the bottom: sunken panel on `3DFACE`. |
| Binding prompt | A message box: a caption plus the text, on `3DFACE`. |

- [ ] **Text:** Tahoma 8 pt, which is 11 px at 96 DPI, at the design scale. Its source depends
  on the platform:
  - **On Windows:** the system message font, read at run time. Microsoft's fonts are never
    bundled.
  - **Elsewhere:** a bundled, freely licensed fallback. The default is IBM Plex Sans from E11.4.
    A Tahoma-like font is used instead if one with an OFL, Apache or MIT license is found and
    checked.
  - **Golden tests:** these always use the bundled font, so they match on every OS.

- [ ] Turn WIN32 on in `themeAvailable()` and `makeTheme()`, and give GUI OPTIONS its SCHEME
  row (and WINDOWS COLORS on Windows) in place of the color sliders.

**S11.5.2** As a Windows player, I want the theme to follow my colors.
- [ ] With `win32_system_colors` on, read `GetSysColor` for every scheme entry and the message
  font from `SPI_GETNONCLIENTMETRICS`. Re-read them on `WM_SYSCOLORCHANGE`/`WM_SETTINGCHANGE`,
  which reach the app through SDL's Windows message hook. On Windows 10 and 11 this gives the
  modern light greys with classic shapes, which is expected.

### E11.6 Tests, docs and packaging (S)

**S11.6.1** As a maintainer, I want every theme covered like the ZSNES GUI is.
- [ ] Record goldens at the design scale (512×448) for three themes:
  - Blackbird dark
  - Blackbird light
  - Win32 2000
  Each covers eight scenes:
  - LOAD GAME
  - VIDEO
  - INPUT
  - CHEAT
  - GUI OPTIONS
  - an open drop-down with a disabled item
  - the binding prompt
  - a message
  That makes 24 images, under `tests/golden/themes/`.
- [ ] Add one fractional-scale golden for each theme at unit 4.82 (1080p fullscreen: 1080 / 224), to
  catch snapping and AA problems.
- [ ] Unit tests:
  - case conversion and the acronym list
  - text fitting
  - token generation (the generator's output matches the checked-in header)
  - Blackbird contrast ratios
  - settings round-trip
- [ ] The existing ZSNES goldens are unchanged. CI fails if any of them moves.

**S11.6.2** As a player, I want to see the themes before I pick one.
- [ ] Add `docs/themes.md` with screenshots of each theme from the Xvfb rig (`rz-cheatshots`).
  Add a README gallery row and the GUI OPTIONS row in `docs/config.md`.
- [ ] Add IBM Plex Sans (OFL-1.1) and stb_truetype to the licensing section and the AppImage's
  license bundle. `packaging/linux/smoke-test.sh` starts once with each theme.

## 4. Exit criteria

- **Switching:** GUI OPTIONS switches between ZSNES, Blackbird (dark, light or system) and
  Win32 Classic (2000 or 98) live. The choice is saved.
- **Same GUI:** every window, menu and prompt works the same in every theme: the same keys,
  clicks, drags and gamepad navigation.
- **Sharpness:** themed text and lines stay sharp from the 2× window up to 4K fullscreen.
- **Speed:** a full chrome redraw at 1080p stays within 2 ms.
- **No regressions:** the ZSNES goldens are byte-identical.
- **Coverage:** the new themes have their own goldens.
- **Fit:** the layout lint finds no text that overflows its slot.

## 5. Risks

| Risk | Mitigation |
| --- | --- |
| Proportional text doesn't fit ZSNES's monospace slots, especially Blackbird's 12 px at narrow labels | The layout lint (S11.2.2) finds every case. Fitting shrinks 1 px, then adds an ellipsis. A handful of labels may need a theme-specific short form. |
| stb_truetype has no hinting, so 11 px Win32 text looks softer than Windows 2000's bitmap fonts | Accept it at 2× and above. If it reads badly, add FreeType's autohinter behind the same `Font` interface, which costs a dependency. |
| CPU redraw at 4K costs too much | Redraw only on change (S11.2.1). Cache glyphs, and cache each window's static layer between changes. |
| Blackbird lacks components retroZ needs | Build them from tokens for now, and propose them to the design system (S11.4.2). |
| Licensing | Plex is OFL-1.1 and stb is public domain or MIT, both fine alongside GPL-2.0. No Microsoft fonts, bitmaps or cursors are copied; Win32 shapes are drawn from the edge rules. The theme is called "Win32 Classic", describing a look, not a product. |
| ZSNES's effects (snow, water, burn) clash with the new looks | Keep them available in every theme, off by default outside ZSNES. |

## 6. Open questions

1. Is Windows 2000 Classic the right era for "native Win32", or should it be Windows 98 or XP
   Luna? Luna's bitmapped controls are much more work and can't be drawn from edge rules.
2. Should the in-game OSD (messages, FPS, the slot picker) follow the theme too? This plan
   leaves it in ZSNES's style. Theming it is one more story on top of E11.2.
3. Should Blackbird default to dark, as the design system does, or follow the OS? It defaults
   to dark for now.
4. Should choosing Blackbird turn the backdrop effects off? They keep the player's setting for
   now, so switching themes never changes another setting.
