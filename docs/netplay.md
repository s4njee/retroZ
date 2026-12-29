# Netplay

Enable **ALLOW NETWORK ACCESS** under **CONFIG → OPTIONS**, load the same game on both
computers, then open **NETPLAY → INTERNET** in the classic menus. The host listens on
UDP port 46920. The other player enters the host's IPv4 address or hostname, optionally
with `:port`, and chooses **JOIN**. If the host is behind a router, direct Internet play
requires forwarding that UDP port to the host. Each player uses their Player 1 bindings.
The host controls game port 1 and the guest controls game port 2. Each can choose zero
to six frames of input delay before connecting. **DISCONNECT** ends the session.

Hosting or joining reloads the game from power-on. Both peers need the same game
checksum, core name and version, options, controller devices and initial state,
including any battery-backed progress. retroZ reports which comparison failed.
Savestate operations, rewind, cheats, core changes and speed changes are unavailable
while connected. Opening the GUI pauses local play. The other player can advance only
to the rollback limit before waiting.

## Protocol choice

[RetroArch netplay](https://github.com/libretro/docs/blob/master/docs/development/retroarch/netplay.md)
uses reliable TCP, synchronizes joining players through a host state, and defines
commands for spectators, device assignments and play started midway through a session.
Implementing it would let retroZ join compatible RetroArch hosts but would require
matching RetroArch's state transfer, session events and device semantics.

retroZ's first protocol uses bounded UDP messages for two joypads, starts both peers
together, repeats recent inputs to recover loss, and predicts missing input from the last
known sample. A correction restores a local checkpoint and replays up to 12 frames.
Only controller input and compatibility identifiers cross the network. This version
has no relay, lobby, encryption, mid-game join, or RetroArch wire compatibility.
Only connect to a peer you know. The test exercises real UDP sockets in two processes,
with a third reference run that receives every input on time.

## State benchmarks

The local eligibility check measures the 95th-percentile save and load latency across
24 pairs of in-memory operations. It requires a state no larger than 8 MiB and a
combined latency below one quarter of the core's frame period. Cores that declare
incomplete serialization, use hardware rendering, or have multiple discs are excluded.
A fast state establishes the timing requirement. Individual titles still need
two-player input and deterministic execution.

The table records an Apple Silicon M1 Max Release build, using the bundled cores and
22 original fixtures. The timing threshold rejected bsnes on this run. The memory
and timing thresholds rejected melonDS DS. FinalBurn Neo needs a complete, player-owned
ROM set before its state can be measured. The timing probe runs on the player's machine.

| Core | Fixture | Bytes | Save p95 (ms) | Load p95 (ms) | Timing and size gate |
| --- | --- | ---: | ---: | ---: | --- |
| snes9x | `loop.sfc` | 823,407 | 0.090 | 0.059 | eligible |
| bsnes | `loop.sfc` | 282,231 | 0.085 | 8.140 | unavailable |
| mesen | `loop.nes` | 35,840 | 0.092 | 0.092 | eligible |
| gambatte | `loop.gb` | 18,742 | 0.008 | 0.003 | eligible |
| mgba | `loop.gba` | 528,448 | 0.249 | 0.208 | eligible |
| melondsds | `loop.nds` | 19,219,831 | 1.941 | 9.840 | unavailable |
| genesis_plus_gx | `loop.md` | 1,036,288 | 0.018 | 0.056 | eligible |
| genesis_plus_gx | `loop.sms` | 1,036,288 | 0.013 | 0.050 | eligible |
| genesis_plus_gx | `loop.gg` | 1,036,288 | 0.016 | 0.071 | eligible |
| genesis_plus_gx | `sega-cd.cue` | 1,036,288 | 0.049 | 0.069 | eligible |
| picodrive | `loop.32x` | 679,178 | 0.065 | 0.019 | eligible |
| mednafen_pce | `loop.pce` | 84,929 | 0.007 | 0.009 | eligible |
| mednafen_pce | `loop.sgx` | 178,926 | 0.011 | 0.012 | eligible |
| mednafen_pce | `pce-cd.cue` | 2,516,968 | 0.108 | 0.019 | eligible |
| mednafen_ngp | `loop.ngp` | 31,743 | 0.017 | 0.024 | eligible |
| mednafen_ngp | `loop.ngc` | 31,743 | 0.008 | 0.011 | eligible |
| mednafen_wswan | `loop.ws` | 96,731 | 0.010 | 0.020 | eligible |
| mednafen_wswan | `loop.wsc` | 96,731 | 0.007 | 0.016 | eligible |
| mednafen_vb | `loop.vb` | 395,675 | 0.038 | 0.032 | eligible |
| stella | `loop.a26` | 1,228 | 0.007 | 0.008 | eligible |
| prosystem | `loop.a78` | 49,221 | 0.001 | 0.000 | eligible |
| handy | `loop.lnx` | 134,422 | 0.017 | 0.033 | eligible |
