# Cheats

retroZ has ZSNES's CHEAT menu on every system it runs. Two kinds of cheat share the list:

- **Codes** (CHEAT → ADD CODE, or a `.cht` file) go to the core through `retro_cheat_set`. The
  core knows its system's encodings, and Game Genie codes can patch what the game reads from ROM,
  which only the core can do. retroZ checks each code first (`src/emu/CheatCodes.cpp`), since a
  core says nothing about a code it can't read.
- **RAM cheats** (CHEAT → SEARCH, then ADD) are a value retroZ writes into the game's RAM before
  every frame, as ZSNES did.

## Codes per system

| System | Core | Formats | Examples |
| --- | --- | --- | --- |
| SNES | snes9x | Game Genie (with the dash), Pro Action Replay, `AAAAAA:VV` | `C2A6-D4DD`, `7E0DBF63`, `7E0DBF:63` |
| NES | Mesen | Game Genie (6 or 8 letters), Pro Action Rocky (8 hex digits), RAM codes `AAAA:VV` and `AAAA?CC:VV` (only when the value was CC) | `SXIOPO`, `0075:09` |
| Game Boy / Color | gambatte | Game Genie `XXX-XXX` or `XXX-XXX-XXX`, GameShark `01VVLLHH` | `00A-17B-C49`, `010FC2D0` |
| Game Boy Advance | mGBA | GameShark / Action Replay (two 8-digit halves), CodeBreaker (8 + 4 digits) | `0123ABCD 4567EF01`, `3200A4C3 0063` |
| PlayStation | SwanStation | GameShark (8 + 4 digits) | `8009C6E4 0FFF` |
| Nintendo 64 | Mupen64Plus-Next | GameShark (8 + 4 digits), including `D0`/`D1` activators | `8033B21E 0064` |

A code with several lines joins them with `+`, as in RetroArch's cheat files:
`D00C7BF5 0020+81369C70 4200`. retroZ also accepts the lines separated by spaces, and GBA
halves typed without the space. ADD CODE takes up to 64 characters; the list shortens long
codes with `..` and shows the selected one in full under the list.

ADD CODE refuses a code that isn't one of the formats above with "INVALID CODE.". Codes from a
`.cht` file that don't fit load switched off (the log says which). For a core retroZ doesn't
know, any code is passed on as typed.

Mesen reads only one code per call, so retroZ sends each part of an NES code on its own. On
other systems the parts go together, because a later line can depend on an earlier one (the
PlayStation and N64 `D0` activators). GameShark codes on the Game Boy take effect during the
game's VBlank interrupt, as on the real device.

## CHEAT SEARCH and RAM cheats

CHEAT SEARCH looks at the RAM a player would search, taken from the core's memory map
(`SET_MEMORY_MAPS`) or its `RETRO_MEMORY_SYSTEM_RAM` (`src/emu/CheatMemory.cpp`):

| System | RAM searched | Addresses | Code equivalent |
| --- | --- | --- | --- |
| SNES | WRAM | `7E0000`–`7FFFFF` | PAR `7E0DBF63` |
| NES | internal RAM, cartridge work RAM | `0000`–`07FF`, `6000`–`7FFF` | `0075:09` |
| Game Boy / Color | WRAM, HRAM; Color WRAM banks 2–7 | `C000`–`DFFF`, `FF80`–`FFFE`; `10000`–`15FFF` | GameShark `0163BF0D` (none for banks 2–7) |
| Game Boy Advance | EWRAM, IWRAM | `02000000`–`0203FFFF`, `03000000`–`03007FFF` | CodeBreaker `32001234 0063` |
| PlayStation | main RAM | `80000000`–`801FFFFF` | GameShark `30012345 0063` |
| Nintendo 64 | RDRAM | `80000000`–`807FFFFF` | GameShark `80123456 0063` |

Values of 2–4 bytes are little-endian, except on the N64, where they are big-endian like the
console. Mupen64Plus keeps RDRAM in host-order 32-bit words; retroZ reads and writes it in the
N64's byte order. A core that exposes no RAM can't be searched: CHEAT → SEARCH says so.

RAM cheats are saved in the `.cht` file with their system address (`cheatN_retroz_address`)
and, for RetroArch, their offset in the searched RAM (`cheatN_address`). Files with only the
offset (RetroArch's, or older retroZ files) are read through the same RAM layout.

## Tests

- `tests/unit/test_cheats.cpp`: code checking for every format, the RAM layouts built from each
  core's memory map, N64 byte order, code equivalents, `.cht` files, and the search (including
  its speed over N64's 8 MB).
- `tests/unit/test_core_cheats.cpp`: runs snes9x, Mesen, gambatte and mGBA on small ROMs written
  by the test that copy bytes every frame. It checks that a Game Genie code patches what the game
  reads from ROM, that RAM-write codes and `+`-joined codes reach the game and switch off again,
  and that retroZ's RAM cheats land where the game reads them. It needs the cores, so it runs in
  the packaging build (`packaging/linux/build-in-container.sh`) after `tools/fetch-cores.py`:

  ```bash
  RETROZ_CORES_DIR=path/to/cores build/linux-debug/tests/retroz_tests -tc='bundled cores*'
  ```

### Manual checklist: PlayStation and N64

These need a BIOS or boot code the tests can't make, so check them with real games before a
release:

1. Load a PlayStation game, add a known GameShark code (for example infinite health from a
   cheat database), and check that it works in game; switch it off and check that it stops.
2. Add a two-line code with a `D0` activator and check that it works only when the condition
   holds.
3. Use CHEAT SEARCH on a visible counter (lives, money): narrow it down with exact and
   comparative searches, ADD it, and check that the value stays frozen. The address should start
   with `80`.
4. Repeat 1–3 with an N64 game. For step 3 use a 2-byte value as well as a 1-byte one: the
   value in the result list must match the game's, and the code equivalent must work when typed
   into ADD CODE.
5. Reset the game (GAME → RESET) and load a savestate; the cheats must still apply.
