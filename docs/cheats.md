# Cheats

retroZ has ZSNES's CHEAT menu on every system it runs: SNES, NES, Game Boy, Game Boy Color, Game
Boy Advance, PlayStation, Nintendo 64, Nintendo DS, Genesis / Mega Drive, Master System,
Game Gear, Sega CD and 32X. There are two ways to cheat:

- **Type in a code** you found somewhere: Game Genie, Pro Action Replay, GameShark, Action
  Replay or CodeBreaker, whichever the system uses.
- **Find your own** with CHEAT SEARCH: tell it a number the game shows (lives, money, health),
  play a little, tell it the new number, and in a few rounds it finds where the game keeps it.
  Then freeze it at any value you like.

The screenshots below are from *Super Mario Advance 2* on the Game Boy Advance; the windows
are the same on every system.

- [Opening the CHEAT menu](#opening-the-cheat-menu)
- [Entering a code](#entering-a-code)
- [Managing your cheats](#managing-your-cheats)
- [Finding your own cheats with CHEAT SEARCH](#finding-your-own-cheats-with-cheat-search)
- [Keyboard shortcuts](#keyboard-shortcuts)
- [Troubleshooting](#troubleshooting)
- [How it works](#how-it-works)

## Opening the CHEAT menu

Load a game, press **Esc** to open the GUI, and click **CHEAT** (or press **H**).

<img src="screenshots/cheats/menu.png" width="440" alt="The CHEAT menu open over a paused game">

| Item | What it does |
| --- | --- |
| ADD CODE | Opens the cheat list with the cursor in the code box |
| BROWSE | Opens the same window with the list selected, to switch cheats on and off |
| SEARCH | Opens CHEAT SEARCH, to find your own cheats |

The CHEAT menu is greyed out until a game is running.

## Entering a code

1. Choose **CHEAT → ADD CODE**.
2. Type the code in **ENTER CODE**. Upper or lower case both work.
3. Press **Enter** to move to **DESCRIPTION**, and type a name for the cheat (optional: without
   one, the code's type is used, such as "GAMESHARK").
4. Press **Enter** again, or click **ADD**. The cheat goes into the list, switched on.

<img src="screenshots/cheats/add-code.png" width="440" alt="ADD CODE with a CodeBreaker code and a description typed in">

The line under the boxes lists the formats the running system takes:

| System | Codes | Examples |
| --- | --- | --- |
| SNES | Game Genie (with the dash), Pro Action Replay | `C2A6-D4DD`, `7E0DBF63` |
| NES | Game Genie (6 or 8 letters), Pro Action Rocky, RAM codes | `SXIOPO`, `0075:09` |
| Game Boy / Color | Game Genie (with dashes), GameShark | `00A-17B-C49`, `010FC2D0` |
| Game Boy Advance | GameShark, Action Replay, CodeBreaker | `0123ABCD 4567EF01`, `3200A4C3 0063` |
| PlayStation | GameShark | `8009C6E4 0FFF` |
| Nintendo 64 | GameShark | `8033B21E 0064` |
| Nintendo DS | Action Replay DS | `22123456 00000063` |
| GameCube, Wii | Gecko; Action Replay with `AR:` in front; encrypted Action Replay | `04123456 00000063`, `AR:04123456 00000063`, `1A2B-3C4D-5E6F7` |
| Genesis / Mega Drive, Sega CD, 32X | Game Genie (four characters on each side), Pro Action Replay (24-bit address and 16-bit value) | `EJCA-AEJA`, `FF0030:5555` |
| Master System, Game Gear | Game Genie (two or three groups), Pro Action Replay, RAM codes | `224-00F-A0E`, `00C0-3055`, `C030:55` |

**Codes with several lines.** Some codes are more than one line, for example an N64 "moon
jump" with an activator line. Type the lines on one row joined with `+`:
`D00C7BF5 0020+81369C70 4200`. Spaces between the lines work too. The box takes up to 512
characters and scrolls as you type.

**GameCube and Wii.** Gecko and Action Replay codes look the same, but the same digits can mean
different things. retroZ takes a code as Gecko's, which most codes for these systems are now.
For an Action Replay code, type `AR:` first. While any code is on, Dolphin switches off the
fixes it has built in for a few games, until the game is loaded again.

**Mistyped codes.** retroZ checks every code against the system's formats before adding it. A
code it can't read is refused with **INVALID CODE.** at the bottom of the screen, and stays in
the box so you can fix it. Here a SNES Game Genie code was typed while playing a GBA game:

<img src="screenshots/cheats/invalid-code.png" width="440" alt="A SNES code refused on a GBA game with INVALID CODE.">

Some codes only take effect after the game reaches a certain point, or after a reset (**GAME →
RESET**), as the note in the window says.

## Managing your cheats

**CHEAT → BROWSE** (or a click in the list) selects the list:

<img src="screenshots/cheats/list.png" width="440" alt="The cheat list with a RAM cheat switched off and a CodeBreaker code switched on">

- **TGL** shows whether each cheat is ON or OFF. **TOGGLE** (or **T**) switches the selected
  one.
- **REMOVE** (or **R**) deletes the selected cheat.
- Codes too long for the CODE column end in `..`; the selected one is shown in full under the
  list.
- A cheat from CHEAT SEARCH shows as *address=value* (`030042BC=62` above).
- **SAVE** writes the list to the game's `.cht` file, next to its battery save in the `saves`
  folder. **LOAD** reads it back. Tick **AUTO-LOAD .CHT FILE AT GAME LOAD** to have it loaded
  whenever the game starts.

The `.cht` files use RetroArch's format, so RetroArch's cheat files (including its cheat
database) work in retroZ; copy one next to the game's battery save with the game's name. Cheat
files from ZSNES load too. When a file has a code that doesn't fit the system, that cheat loads
switched off.

**FIX** (ZSNES's "make permanent") can't work in retroZ, because the emulator core owns the
game's memory; it says so.

## Finding your own cheats with CHEAT SEARCH

This example finds Mario's lives in *Super Mario Advance 2* and sets them to 99. The same steps
work for any number a game shows.

**1. Choose what to search for.** Open **CHEAT → SEARCH**.

<img src="screenshots/cheats/search-start.png" width="440" alt="CHEAT SEARCH: size, number base and search type">

- **Size**: how big the number can get. Lives, items and most counters fit in **1 BYTE**
  (0-255). Use 2 bytes for money or scores up to 65,535, and 3 or 4 for bigger ones.
- **DEC / HEX**: whether you'll type the number in decimal (as the game shows it) or in hex.
- **EXACT VALUE SEARCH** when you can see the number. **COMPARATIVE SEARCH** when you can't
  (a health bar, a timer): you then tell retroZ whether the hidden value went up, went down or
  stayed the same.

Click **START**, or press **Enter**.

**2. Enter the number the game shows now.** Mario had 4 lives:

<img src="screenshots/cheats/search-value.png" width="440" alt="ENTER VALUE: 4, with 294,912 bytes still to search">

\# OF RESULTS is how many places in the game's memory are still candidates. At the start that
is all of it (here 294,912 bytes: the GBA's two work RAMs).

**3. Press Enter (SEARCH), then go back to the game.** retroZ narrows the candidates and asks you
to play on:

<img src="screenshots/cheats/search-return.png" width="440" alt="NOW RETURN TO YOUR GAME, 634 results">

Press **Esc** twice to close the window and resume. Play until the number changes. Here Mario
lost a life.

**4. Search again with the new number.** Open the GUI, choose **CHEAT → SEARCH** again (it
remembers where you were), type the new number and press **Enter**. Repeat until only a few
results are left. Here, 4 lives then 3 left five candidates, and 2 left two:

<img src="screenshots/cheats/search-next.png" width="440" alt="Searching for 2 with five results left">

**5. Look at the results.** Click **VIEW** (or press **V**):

<img src="screenshots/cheats/search-results.png" width="440" alt="Two results at 030042BC and 03004326, both holding 1">

ADDR is where the value lives, in the system's own addresses. VALUE is what's there now and
PVALUE what was there at the previous search. Both hold **1** although Mario has 2 lives: many
games count from 0. The exact search allows for that, as ZSNES's did: the first search also
matches one less than the number you type, and keeps following those places.

**6. Add it as a cheat.** Select a result and click **ADD** (or press **Enter**). Type the value
to freeze it at, and a description:

<img src="screenshots/cheats/search-add.png" width="440" alt="ADD: new value 98, description LIVES, code equivalent 330042BC 0062">

Since this game counts from 0, 98 shows as 99. **CODE EQUIVALENT** is the same cheat as a code
for the system (a CodeBreaker code here), which you can write down, share or type into ADD CODE
later. **USE ONLY UPPER BYTE** freezes just the highest byte of a multi-byte value.

**7. Play.** Press **Enter** to add the cheat, then **Esc** twice. retroZ writes the value into the
game's memory before every frame, so it stays put however many lives Mario loses:

<img src="screenshots/cheats/lives-99.png" width="440" alt="Mario with 99 lives in game">

If two results are left and you aren't sure which is the real one, add the first: if nothing
changes in the game, remove it and add the other. The code equivalent works as a typed code too:
`330042BC 0009` gives 10 lives.

<img src="screenshots/cheats/lives-10.png" width="440" alt="Mario with 10 lives from a typed CodeBreaker code">

**Tips**

- Too many results after a few rounds? The value may be bigger than you chose (try 2 bytes),
  or stored differently from how it's shown (try COMPARATIVE SEARCH).
- No results at all? The game may keep the number as separate digits, or as something like
  "lives − 1" that the first search didn't catch. RESTART and try comparative searches.
- **RESTART** (or **R**) starts a new search.
- The search covers the RAM a player would search on each system (see
  [What CHEAT SEARCH looks at](#what-cheat-search-looks-at)). On a core that doesn't share its
  RAM, CHEAT → SEARCH says "CHEAT SEARCH ISN'T AVAILABLE FOR THIS CORE."

## Keyboard shortcuts

Every button also has a key, as in ZSNES. **Esc** closes the window; your cheats and the search
are kept.

| Window | Keys |
| --- | --- |
| CHEAT, list selected | **↑ ↓ Page Up Page Down Home End** move, **T** toggle, **R** remove, **S** save, **L** load, **A** auto-load, **Tab** to the code box |
| CHEAT, typing | **Enter** goes from the code to the description, then adds; **Tab** switches between the boxes |
| CHEAT SEARCH, start | **1**–**4** size, **D** decimal, **H** hex, **E** exact, **C** comparative, **Enter** start |
| CHEAT SEARCH, search | type the value, **Enter** search, **V** view results, **R** restart. Comparative: **N** greater, **E** less, **W** equal, **A** not equal |
| CHEAT SEARCH, results | **↑ ↓ Page Up Page Down Home End** move, **Enter** or **A** add, **R** return |
| CHEAT SEARCH, add | type the value, **Tab** to the description, **Enter** add |

## Troubleshooting

| Problem | What to try |
| --- | --- |
| A code does nothing | Check it's for the same version (region, revision) of the game. Some codes need a reset (GAME → RESET) or need the game to reach a certain point. Game Boy GameShark codes apply when the game redraws the screen, as on the real device. |
| INVALID CODE. | The code isn't one of the system's formats (see the table in [Entering a code](#entering-a-code)): a missing dash in a Game Genie code, a digit too many or too few, or a code for another system. |
| A code works, then the game crashes or glitches | Some codes need a "master" or activator line; join it to the code with `+`. |
| No GameCube or Wii code does anything | CONFIG → CORE OPTS → Internal Cheats must be on, as it is unless you changed it. Load the game again after changing it. Try `AR:` in front of an Action Replay code. |
| CHEAT SEARCH isn't available | The core doesn't share its RAM with frontends. All the cores retroZ bundles do. |
| A cheat from a `.cht` file shows OFF | The code didn't fit the system's formats when it loaded; the log says which. |

## How it works

This part is for developers.

**Codes** go to the core through `retro_cheat_set`. The core knows its system's encodings, and
Game Genie codes patch what the game reads from ROM, which only the core can do. Cores don't
report a code they can't read, so retroZ checks each one first (`src/emu/CheatCodes.cpp`) and
writes it as the core parses it: mGBA, for example, drops a GBA code typed without the space in
the middle. Mesen reads one code per call, so retroZ sends each part of an NES code on its own;
other systems get the parts together, because a later line can depend on an earlier one.

| System | Core | Formats accepted |
| --- | --- | --- |
| SNES | snes9x | Game Genie, PAR, `AAAAAA:VV` (snes9x no longer reads Gold Finger codes) |
| NES | Mesen | Game Genie, Pro Action Rocky, `AAAA:VV`, `AAAA?CC:VV` (only when the value was CC) |
| Game Boy / Color | gambatte | Game Genie `XXX-XXX` and `XXX-XXX-XXX`, GameShark `01VVLLHH` |
| Game Boy Advance | mGBA | GameShark / Action Replay (8 + 8 digits), CodeBreaker (8 + 4) |
| PlayStation | SwanStation | GameShark (8 + 4), any number of lines |
| Nintendo 64 | Mupen64Plus-Next | GameShark (8 + 4), including `D0`/`D1` activators |
| Nintendo DS | melonDS DS | Action Replay DS (8 + 8), any number of lines |
| GameCube, Wii | Dolphin | Gecko (8 + 8); Action Replay (8 + 8) after `AR:`, or encrypted (4 + 4 + 5) |

Dolphin's core only switches codes that are in its own settings file for the game, and ignores
the rest. So retroZ writes the codes that are on to
`saves/<gamecube or wii>/User/GameSettings/<game ID>.ini`, in a block of its own, has the core
read that again, and takes the block out when the game closes (`src/emu/DolphinCheats.cpp`).

**RAM cheats** are written by retroZ into the game's RAM before every frame, as ZSNES did.

### What CHEAT SEARCH looks at

The RAM comes from the core's memory map (`SET_MEMORY_MAPS`) or its
`RETRO_MEMORY_SYSTEM_RAM`, whichever has it (`src/emu/CheatMemory.cpp`):

| System | RAM searched | Addresses | Code equivalent |
| --- | --- | --- | --- |
| SNES | WRAM | `7E0000`–`7FFFFF` | PAR `7E0DBF63` |
| NES | internal RAM, cartridge work RAM | `0000`–`07FF`, `6000`–`7FFF` | `0075:09` |
| Game Boy / Color | WRAM, HRAM; Color WRAM banks 2–7 | `C000`–`DFFF`, `FF80`–`FFFE`; `10000`–`15FFF` | GameShark `0163BF0D` (none for banks 2–7) |
| Game Boy Advance | EWRAM, IWRAM | `02000000`–`0203FFFF`, `03000000`–`03007FFF` | CodeBreaker `32001234 0063` |
| PlayStation | main RAM | `80000000`–`801FFFFF` | GameShark `30012345 0063` |
| Nintendo 64 | RDRAM | `80000000`–`807FFFFF` | GameShark `80123456 0063` |
| Nintendo DS | main RAM | `02000000`–`023FFFFF` | Action Replay DS `22123456 00000063` |
| GameCube | main RAM | `80000000`–`817FFFFF` | Gecko `00123456 00000063` |
| Wii | MEM1, MEM2 | `80000000`–`817FFFFF`, `90000000`–`93FFFFFF` | Gecko `00123456 00000063` (none for MEM2) |

Values of 2–4 bytes are little-endian, except on the N64, GameCube and Wii, where they are
big-endian like the consoles. Mupen64Plus keeps RDRAM in host-order 32-bit words; retroZ reads and writes it in the
N64's byte order. Searching the N64's 8 MB takes about 17 ms a step in a Release build.

RAM cheats are saved in the `.cht` file with their system address (`cheatN_retroz_address`)
and, for RetroArch, their offset in the searched RAM (`cheatN_address`). Files with only the
offset (RetroArch's, or older retroZ files) are read through the same RAM layout.

### Tests

- `tests/unit/test_cheats.cpp`: code checking for every format, the RAM layouts built from each
  core's memory map, N64 byte order, code equivalents, `.cht` files and the search.
- `tests/unit/test_core_cheats.cpp`: runs snes9x, Mesen, gambatte, mGBA and melonDS DS on small
  ROMs written by the test, which copy bytes every frame so the test sees what the game reads. It checks
  Game Genie ROM patches (not on the DS, which has no Game Genie), RAM-write and `+`-joined codes, switching codes off, codes after a
  reset and a savestate load, and retroZ's RAM cheats. It needs the cores, so the packaging
  build runs it after `tools/fetch-cores.py`:

  ```bash
  RETROZ_CORES_DIR=path/to/cores build/linux-debug/tests/retroz_tests -tc='bundled cores*'
  ```

### Manual checklist: PlayStation and N64

These need a BIOS or boot code the tests can't make, so check them with real games before a
release:

1. Load a PlayStation game, add a known GameShark code, check that it works in game, switch it
   off and check that it stops.
2. Add a two-line code with a `D0` activator and check that it works only when the condition
   holds.
3. Use CHEAT SEARCH on a visible counter, ADD it, and check that the value stays frozen. The
   address should start with `80`.
4. Repeat 1–3 with an N64 game. For step 3 also use a 2-byte value: the value in the result
   list must match the game's, and the code equivalent must work when typed into ADD CODE.
5. Reset the game and load a savestate; the cheats must still apply. On PlayStation, also swap
   discs.

---

*Super Mario Advance 2* is © Nintendo; it appears in the screenshots for illustration only.
retroZ includes no games.
