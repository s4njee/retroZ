# Plan: the library frontend

A second front end for retroZ, in the look of the *xxplorer* design system: consoles in a
sidebar, and a grid of games that play the videos Skyscraper scraped for them. The ZSNES GUI
stays, with its themes and its golden images unchanged.

**Mock-up:** <https://claude.ai/artifact/QSvAaA5veJhHc1cLJXQCuC>. The first frame works: press
Play on it, then use the arrow keys, Enter, Esc, the sidebar, search and the Videos button. The
other frames show one state each. Its games, footage and covers are invented samples.

**Status (2026-12-27):** the user agreed the design. SX16.1 to SX16.6, SX16.8
and SX16.9 are built: retroZ opens with the library, in `src/library/` and `src/app/LibraryScreen.*`,
plays the selected game's video, and gets pictures and videos with Skyscraper. The full gamepad
controls (SX16.7) are next.

---

## 1. What this changes in the plan

Two documents rule this feature out today:

- `plan.md` §1.1 has "no library scan" as part of the *Instant boot* goal, and §1.2 lists "a game
  library or collection browser" as a non-goal.
- `expansion-backlog.md` lists "A game library with box art and scraping" under *Not planned*.

The request replaces those decisions. *Instant boot* is worth keeping, so this plan holds to it
in three ways: opening a ROM directly never scans anything, the library draws from a saved index
before it looks at the disk, and with no folder added there is no library work at all.

The lines to change once the design is agreed: the two in `plan.md`, the row in `expansion-backlog.md`
(which becomes X16, section 7), and Q7 in `docs/backlog.md`, whose favourites and play time
should use the store from SX16.3. They aren't changed yet, because other work has those files
open.

## 2. Decisions

Each says what was rejected and why, so it can be changed before work starts.

1. **The library is its own layer, not a theme.** Themes restyle ZSNES's windows without moving
   them (`docs/themes-plan.md`, decision 1), and those windows live in a 256×224 space. A
   resizable grid can't. A new `src/library/` draws at device resolution, and a setting chooses
   it: `[gui] frontend = zsnes | library`.
   - **Kept:** the five lifecycle states. When the GUI is visible, a new `GuiLayer` says who
     draws: the ZSNES GUI, the library or the pause menu.
   - **Reused:** `Raster`, `Font`, `Presenter`, the redraw-only-on-change idea of `DisplayList`,
     and the generated-tokens pattern of `tools/gen-blackbird-tokens.py`.
   - **Rejected:** a separate front-end program. It would have to start retroZ for every game,
     and couldn't show a paused game.
2. **The look comes from xxplorer's tokens.** Colors, spacing, type and radii are generated from
   the design system's `tokens.json`, with a `PROVENANCE.md`. Its rules hold: selection is grey
   and only actions are red; one inset panel; focus rings for keyboard and gamepad only; no
   illustrations in empty states. The console glyphs and the star are **additions**: xxplorer
   has none, so they are drawn to its icon rules (24 grid, 2 px round stroke).
3. **Consoles are ordered by release year,** home consoles first, then handhelds
   (`System::handheld()`). Above them: All games, Favourites, Recently played. Each row shows its
   count. A console without games is hidden.
   - **Rejected:** alphabetical order, which puts Game Boy between GameCube and NES.
4. **The selected game's video plays;** the others show a still. It starts after 400 ms, so moving
   through the grid doesn't start a video on every step. It is muted and loops. Pointing at
   another tile previews that one. The Videos button also offers *every visible game* and *none*.
   With reduced motion switched on in the system, stills are shown.
   - **Agreed with the user (2026-12-26):** the selected game only is the default.
5. **Missing media steps down, and never leaves a hole:** video, then screenshot, then cover, then
   xxplorer's blank page with the file's extension. Every tile keeps the same 4:3 space, so the
   grid doesn't jump as media arrives.
6. **Empty states say which kind of empty.** No folders yet: add one, or open a single game. A
   console with no files: the folder and extensions retroZ looked for. No search result: how many
   other consoles have one, and a button to search them all.
7. **Leaving a game keeps your place.** Esc opens a small pause menu (Resume, Save state, Load
   state, Reset, Classic menus, Back to library). Going back restores the console, scroll position
   and selection, and a bar offers *Resume* and *Close game…* for the paused game. Opening another
   game follows the same path as loading a second game does today.
8. **Classic menus stay the place for emulator settings.** The library has one dialog of its own:
   folders, videos, and pictures. Video, sound, input, cheats and core options open the existing
   ZSNES windows.
   - **Rejected for now:** redoing the settings in the new look. That is 24 windows of work with
     no new function.
9. **retroZ reads scraped media first, and runs Skyscraper later.** Reading is useful alone and
   has no new dependency beyond an XML parser. Section 4 covers both.

### Layout

| Window | What happens |
| --- | --- |
| Default | 1280×800 for the library, remembered separately from the ZSNES window's size |
| Under 720 px wide | The sidebar goes, and the header's title becomes a console picker |
| Full screen on a TV | An interface-size setting (100, 125, 150, 200%); the status bar shows gamepad buttons |

### Controls

| | Keyboard | Mouse | Gamepad |
| --- | --- | --- | --- |
| Move | Arrows, Home, End, Page Up/Down | Click, wheel | D-pad, left stick |
| Play | Enter | Double-click | A |
| Change console | Ctrl/Cmd+Up/Down | Click | LB / RB |
| Next letter | Type the letter | — | LT / RT |
| Search | Ctrl/Cmd+F | Click | Y (needs Q5's on-screen keyboard) |
| Favourite | Ctrl/Cmd+D | Details | X |
| Pause a game | Esc | — | A new binding, shared with Q5 |

Search covers the console you are in. Sorting is by name, last played, release year or rating.

## 3. Finding games

- **The folder decides first.** `roms/snes` holds SNES games. Skyscraper's platform names match
  retroZ's system keys except GameCube, which is `gamecube` here and `gc` there, so both work.
  Collections' long names, such as `Nintendo - GameCube`, work too.
- **Then the extension.** Only a file whose extension several systems share, outside a console's
  folder, is opened to read its header, and only if it is on this computer.
- **Otherwise the scan reads names, sizes and dates, never contents.** This matters with a ROM
  folder in iCloud Drive or OneDrive: reading a file that isn't downloaded would download it. macOS
  marks these files `SF_DATALESS`, Windows with a recall-on-access attribute. The check goes in
  `src/platform/`. Such games get a cloud mark, and playing one downloads it first.
- **Discs named by a `.cue` or `.m3u`** are hidden behind it.
- **Zips** outside a console's folder are opened too, except those over 1 GB. Folders called `media`
  or `downloaded_media`, and names that start with a dot, are skipped.
- **A game that is there both zipped and unpacked** in one folder is listed once, unpacked.
- **Empty files** are left out: they are stand-ins for games kept elsewhere.
- **A folder that can't be read**, such as an unplugged drive, keeps the games it had.
- **The index** is one file in the data folder. It is a cache: deleting it costs a rescan.

## 4. Skyscraper

Read from the documentation and source of the maintained fork, Gemba/skyscraper 3.21.2.

It works in two passes: it scrapes into its own cache, then generates files for a front end. The
cache is documented as not meant to be handled directly, so retroZ reads only the generated files.

| Layout | Game list | Media |
| --- | --- | --- |
| EmulationStation (default) | `<roms>/<console>/gamelist.xml` | `<roms>/<console>/media/{videos,screenshots,covers,wheels,…}/` |
| ES-DE | `~/ES-DE/gamelists/<console>/gamelist.xml` | `~/ES-DE/downloaded_media/<console>/…`, found by name because the list has no media paths |

**First layout to support** (settled 2026-12-26): EmulationStation, Skyscraper's default. Scraping
is done on another computer, `freya.local`: Game Boy Advance, Nintendo 64 and PlayStation are
finished (about 2,800 games, nearly all with a video), and more consoles are running. So the list
and media arrive from elsewhere: paths in it can't be assumed to exist on the computer retroZ runs on.

**Matching a game to its media,** in order: the list's `<path>`, compared with Unicode and letter
case normalized; the file name, if the game has moved; the media file's own name, including the
subfolder. The extension is ignored when names are compared, because the list can name the `.zip` of a
game that retroZ lists unpacked. A disc in its own folder is listed as a `<folder>`, and that entry counts for the disc
inside it.

**Things the user must know:**

- Videos are off by default. Both passes need `--flags videos`.
- Skyscraper's default artwork turns the "screenshot" into a collage of screenshot, box and logo.
  The grid needs an `artwork.xml` with one `<output type="X" resource="X"/>` each for `screenshot`,
  `cover`, `wheel` and `marquee`, which passes the pictures through as they are. An empty one
  doesn't: its pictures point into Skyscraper's cache (tried with 3.21.2).
- Some of retroZ's extensions aren't scanned unless `--addext` names them: `.st`, `.fds`, `.unf`,
  `.unif`, `.cgb`, `.dsi`, `.ids`, `.tgc`, `.wia`, `.dol`, `.elf` and `.prx`.
- ScreenScraper, the main source of videos, limits requests per day. On `freya.local` it worked
  without an account, with 10,000 requests a day; a game takes 4 to 6 of them and about 17 seconds.
- ScreenScraper is asked by the checksum of the whole file, which is slow for discs. A folder of empty
  files with the same names makes it search by name instead; all five games tried were found.

For one console, by hand, with its games in `~/roms/snes` (from the documentation):

```bash
Skyscraper -p snes -i "$HOME/roms/snes" -s screenscraper --flags videos
```

```bash
Skyscraper -p snes -i "$HOME/roms/snes" --flags videos,relative
```

`relative` keeps the paths in the list valid when the folder is used on another computer. The
second command asks before it replaces an existing game list, and writes the list and a `media` folder
beside the games.

**Running it from retroZ (SX16.9).** *Get pictures and videos…* starts an installed
Skyscraper as a separate process, with retroZ's own pass-through artwork and the right `--addext`.
Results go in retroZ's data folder, not beside the games, where they could fill a synced folder.

- retroZ doesn't ship Skyscraper. It is GPL-3.0, which can't be combined with retroZ's GPL-2-only
  parts, though starting it as a separate program is fine. Its releases are Linux AppImages only;
  on macOS and Windows the user builds it.
- retroZ doesn't ask for the ScreenScraper password. That stays in Skyscraper's own `config.ini`.
- It runs for up to six games at a time, all in one folder: once to look them up, once to write their
  pictures and list, which retroZ adds to its own. So results show early, and stopping loses little.
- Games that were never looked up come first (`asked.txt`), so a daily limit doesn't get stuck on
  the same ones. Files that are only in the cloud are left out, as Skyscraper reads whole files.
- While a game is played, the next six wait.
- It gets a terminal of its own on Linux and macOS, as it holds back its output from a pipe; where there is
  none, results still come, but progress moves in steps of six games.
- All of it is in `skyscraper` in retroZ's data folder; `src/library/Scraper.h` lists what is there.
  A picture beside the games isn't changed, and one that retroZ got is shown before it.

## 5. Playing videos

Scraped videos are short H.264 clips in MP4. Eight real ones were 30 seconds at 30 fps, 640×480 to
854×480, 0.4 to 1.0 Mbit/s, and half of them had MP3 sound instead of AAC. SDL3 has no video decoder, so one is needed.

| Option | Verdict |
| --- | --- |
| **FFmpeg, cut down** (MP4, H.264, AAC and MP3 only) | **Recommended.** One code path on all three systems. LGPL-2.1, which fits, as long as `--enable-version3` and `--enable-gpl` stay off. |
| System decoders (AVFoundation, Media Foundation) | No equivalent that is always there on Linux, so three code paths and still FFmpeg |
| libmpv | A whole player, and it brings a full FFmpeg with it |
| pl_mpeg | Tiny, but MPEG-1 only: every video would need converting first |
| OpenH264 | No MP4 reader, and I found conflicting statements about High profile |

It goes in a **separate library, `retroz-video`, opened at run time,** the way librashader is.
Without it the library works and shows stills. That keeps the size and the patent question
(section 8) out of the main program.

**Drawing:** frames upload as three YUV planes and one small shader converts them.

**Measured** in the [video spike](library-video-spike.md) (Apple M1 Max, made-up 640×480 clips): one
preview costs about 4% of one core, twelve about 55%, with no visible stutter on a very busy
computer. *Every visible game* is capped at 12 for now. Not measured: slower computers, playback on
Linux and Windows, and real scraped clips.

**Memory** (videos measured, stills calculated):

| What | Cost |
| --- | --- |
| One playing video at 640×480, four frames queued | about 8 MB (12 took 100 MB) |
| One still at 480×360 | 0.7 MB |
| 120 stills kept (what is visible, and a few screens around it) | 83 MB |

Stills sit in a least-recently-used cache with a 128 MB limit. Scaled copies are saved on disk, so
the original PNG is decoded once. Decoding happens on worker threads, and the grid only creates
tiles for the rows on screen, so the cost follows the window's size, not the library's.

**While a game runs,** no video is decoded and no scan runs.

## 6. Testing

- **Unit tests:** gamelist parsing (including ES-DE's files with two roots, and broken XML),
  matching, scanning, ordering, search, the index file, focus movement in the grid.
- **Golden images:** the scene is drawn by `Raster` on the CPU as well as by OpenGL. The CPU version
  gives images that are the same on every machine, as the raster themes do. One for each state in
  the mock-up.
- **Fuzzing:** the gamelist parser, which reads files retroZ didn't write. The index has a checksum
  that random changes don't get past; its unit tests change and cut it at every byte instead.
- **By hand:** a real scraped folder, on each system.

## 7. Breakdown

In the style of `expansion-backlog.md`, for it to take over as X16. Sizes: S, M, L.

## X16 — Library frontend

**Goal:** a player adds a ROM folder and gets their games by console, with the pictures and videos
Skyscraper found, and can play and come back without touching the ZSNES menus.

**Needs:** X2 (disc detection). SX16.7's gamepad search needs Q5. SX16.3 delivers Q7's store.

**SX16.1** As a developer, I want to know that videos are affordable before building on them. (S)
- [ ] A spike plays 1 and 12 real scraped clips in an SDL3 window on macOS and Linux
      (Windows skipped, as the user asked).
      *Done on macOS with made-up clips ([results](library-video-spike.md)). Real clips exist now, on
      `freya.local`, and still have to be played; so does Linux.*
- [ ] It records CPU use, memory, and the size of the cut-down FFmpeg for each system.
      *Sizes: macOS and Linux. CPU and memory: macOS only.*
- [x] Go or no-go, and the cap for *every visible game*, are written into section 5. *Go, with a cap
      of 12 to be confirmed on a slow computer.*

**SX16.2** As a player, I want retroZ to find my games. (M)
- [x] Folders can be added and removed; `[library]` keys are in `docs/config.md`.
- [x] The scan follows section 3, on a worker thread, and can be cancelled.
- [x] A test proves that a file marked as not downloaded is never opened.
- [x] The index loads in under 50 ms for 5,000 games, and a damaged index means a rescan. *About
      4 ms on an Apple M1 Max.*

**SX16.3** As a player, I want my favourites and play history kept. (S)
- [x] One store, shared with LOAD GAME (Q7): favourite, last played, play time. *`history.txt` in the
      data folder. retroZ records last played and play time from now on; marking and showing them
      comes with SX16.5 and Q7.*
- [x] Renaming a folder doesn't lose it, and it is never written next to the ROMs. *A game is known by
      its console and file name without the extension, as its saves are.*

**SX16.4** As a player, I want the media Skyscraper made to be used. (M)
- [x] Both layouts in section 4 are read, and games are matched in the order given there.
- [x] Files Skyscraper wrote are never changed.
- [x] The parser has unit tests and a fuzz target. pugixml (MIT) is pinned, with its license.
- [ ] Checked with a real scraped folder.

**SX16.5** As a player, I want to browse my games in the new look. (L)
- [x] `[gui] frontend` chooses the front end; the ZSNES GUI's golden images are unchanged.
- [x] The library starts in the dark theme.
- [x] Tokens are generated from xxplorer's `tokens.json`; Xcalibur Inter is bundled under the OFL.
- [x] Sidebar, header, grid, status bar, details and all empty states match the mock-up, with a
      golden image each. *Differences: file names are in Inter instead of
      OpenMono; an empty console offers "Add folder…" instead of "Open folder", since its games can
      be in several.*
- [x] Sorting, search, tile size, narrow windows and the interface-size setting work.
- [x] Keyboard and mouse work as in section 2. Scrolling 5,000 games stays at the display's rate.
      *On an M1 Max a drawing takes 1 ms at 1280x800, 3 ms at 2560x1440 and 6 ms at 3840x2160 when
      the computer isn't busy with other work; nothing is drawn while nothing changes.*

**SX16.6** As a player, I want to start a game and come back to where I was. (M) *(done with SX16.5,
which is of little use without it)*
- [x] With that done, `library` is the default for `[gui] frontend`, and `./build.sh` makes an app that
      opens with it.
- [x] The pause menu, *Back to library* and the paused-game bar work as in decision 7.
- [ ] A missing BIOS, a failed load and a Switch game (Eden) return to the library with a message.
      *Built; only an unsupported file is covered by a test in the running app.*
- [x] Saves are written before the library appears, as they are today when the GUI opens.
- [x] The classic menus open from the library and from a paused game, and return there.

**SX16.7** As a player on a couch, I want to use the library with a gamepad. (S)
- [ ] The gamepad column in section 2 works, and the status bar shows the buttons while one is in
      use.
- [ ] Search opens Q5's on-screen keyboard; until Q5 is done, letter jump stands in for it.

**SX16.8** As a player, I want videos in the grid. (M)
- [ ] `retroz-video` builds in CI on every system, with FFmpeg pinned and its license included. It
      decodes MP3 as well as AAC sound.
      *Set up in `ci.yml` and `package.yml`, which haven't run with it yet. Built by hand on macOS
      arm64; see the end of `library-video-spike.md` for the others.*
- [x] The three Videos settings, the delay, hover and reduced motion work as in decision 4.
      *Linux has no one place that says whether to reduce motion, so there it is not looked at;
      *Don't play videos* does the same.*
- [x] A broken or unsupported video shows its still, and is noted in the log once.
- [x] Nothing decodes while a game runs or the window is hidden. *`library_session` checks both in
      the running app.*

A playing video is drawn below the library's own picture, which is see-through in its place. So
the library isn't drawn again for every frame of a video, and menus and round corners stay on top.
On an M1 Max busy with other work, the library took 11% of one processor core with no video and 62%
with 12 at 30 pictures a second.

**SX16.9** As a player, I want to get pictures and videos without the command line. (M)
- [x] An installed Skyscraper is found; if there is none, the dialog says how to get it. *Where it
      looks, and `[paths] skyscraper`, are in `config.md`.*
- [x] It runs as in section 4, with progress, Stop, and results appearing as they arrive.
- [x] A missing account or a used-up daily limit is explained in words.
- [ ] Tried with an account at ScreenScraper, and on Windows. *Skyscraper 3.21.2 itself was tried on
      macOS on 2026-12-27, with pictures and videos from its import folder. ScreenScraper answered
      its first request without an account with "daily limit reached". On Linux only the tests'
      stand-in ran.*

The tests run `tests/testskyscraper/`, a stand-in that prints what Skyscraper prints and needs no
network.

**Exit criteria:** with a real scraped folder of at least three consoles, a player can find, play,
leave and resume a game with a keyboard, a mouse or a gamepad, on macOS, Windows and Linux. The
ZSNES GUI behaves as before.

**Order:** SX16.1 first. SX16.2 to SX16.6 give a usable library with stills. SX16.8 adds the
videos, and SX16.7 and SX16.9 can come in either order after it.

## 8. Open questions

Decided by the user:

1. **The library in xxplorer's dark theme is what retroZ opens with** (2026-12-27; this replaces the
   answer of 2026-12-26, that the ZSNES GUI stays the default at first). It is the default since
   SX16.5 and SX16.6 are done. The ZSNES GUI stays as `[gui] frontend = zsnes`.
2. **Downloaded media goes in retroZ's data folder,** not beside the games (2026-12-26).

For the project:

3. **H.264 patents.** FFmpeg's license doesn't cover them. Whether retroZ may ship a decoder in its
   downloads needs an answer before release. Keeping it in `retroz-video` means it can be left out
   of a package.
4. **Windows:** the spike skipped it, so SX16.8 has to find out whether `retroz-video` builds and plays
   well there. The library is 2.4 MB on macOS and 3.0 to 3.5 MB on Linux.
