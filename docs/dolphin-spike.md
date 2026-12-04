# Dolphin spike (E12.1)

What happened when retroZ first ran Dolphin's libretro core, before any of M12 was built
([Dolphin plan](dolphin-plan.md)). Done on 2026-12-03 on Linux x86_64.

## What was run

- **The core:** `dolphin_libretro.so` from the libretro buildbot 1.22.2 archive that
  `cores.lock.json` already pins (20 MB, built 2025-11-19). It reports SCM revision
  `fd1aca3af7db75504ed7512406d8a4cf4187110a` of `libretro/dolphin`. Per decision, it's only
  for testing and isn't added to the bundled cores.
- **Dolphin's data:** `Data/Sys` at that same commit (2,498 files, 14 MB on disk), fetched with
  a sparse, blobless clone and put where the core looks: `<system>/dolphin-emu/Sys`.
- **The game:** `loop.dol`, a GameCube program `tools/make-test-roms.py` now writes. It's a
  32-byte PowerPC loop that counts in RAM at `0x80400000` and draws nothing.
- **Where:**
  - retroZ's Release build, windowed under Xvfb (Mesa llvmpipe, GL 4.6) in the Arch test
    container.
  - The Debug build on the host with SDL's offscreen video driver (EGL), under gdb.

## What worked

- **Boot:** the core loads, takes a GL 3.3 core context from retroZ (M7's path), and starts
  Dolphin's OpenGL backend: "All used OGL Extensions are available". It boots the DOL in
  GameCube mode with the JIT and fastmem, with the CPU on its own thread.
- **Speed:** a steady 50.0 fps. A DOL has no disc, so Dolphin picks PAL timing.
- **The GUI:** Esc pauses and shows the GUI over the frozen frame; RUN resumes; GAME → QUIT
  shuts down cleanly (exit 0).
- **Savestates:** SAVE STATE and OPEN STATE work through STATE CONFIRM. A state is 88 MB,
  saved in 91 ms and loaded in 179 ms.
- **Directories:** `User` went to `<saves>/User` and `Sys` was found under the system folder,
  as the plan expects.
- **Declined calls:** retroZ declined only one environment call, 30
  (`GET_CORE_ASSETS_DIRECTORY`). The plan already covers it (decision 6, S12.4.1).

## What broke, and what changed

| Finding | Effect | What was done |
| --- | --- | --- |
| retroZ called `retro_serialize_size` without the core's GL context current; `retro_serialize` already had it | Dolphin works out a state's size by saving one, so it touched GL from the wrong context | **Fixed:** `Session::stateSize()` calls it in the core's context, and a save asks for the size once instead of three times. The GL test core now reports no savestates unless its own context is current, so `retroz_gl_tests` catches a regression (it fails without the fix). |
| Without a GL context (`--headless`), the core falls back to its Null video backend and then crashes inside `retro_run` (SIGSEGV) | Headless runs can't be used with this core as it stands | **Plan updated:** headless runs of HW-render cores use SDL's offscreen EGL context, which worked on the host. The Null backend is only tried again with a source-built core (E12.10). |
| In Docker, the process dies with SIGBUS right after starting | Dolphin backs the emulated RAM with shared memory, and Docker's `/dev/shm` is 64 MB by default | **Plan updated:** test and smoke-test containers run with `--shm-size=1g`. The same could affect players in sandboxes with a small `/dev/shm`, so the core's failure should become a clear message (E12.9). |
| Dolphin warns "Failed to create shared context for shader compiling" | Shaders compile on the emulation thread, which may stutter in real games | **Recorded:** the fork's GL context can't make extra contexts. RetroArch is in the same position. Measure it with a real game. |
| An assertion inside the core's own `retro_serialize`: "buffer_ptr != nullptr" in `OGLTexture::Create` | The state still saves and loads. It looks like Dolphin's CPU thread making a GL texture during a save | **Recorded:** try again with the core's dual-core option off. If it remains, report it to `libretro/dolphin`. |
| A state is 88 MB, stored uncompressed | Ten slots of one game take nearly 1 GB | **Plan updated:** S12.7.1 compresses large states. |

## Which upstream tags the fork carries

Compared on 2026-12-03:

- **Contained:** `libretro/dolphin`'s `master` contains every Dolphin release tag from `5.0` to
  `2609b`: 2407, 2409, 2412, 2503, 2503a, 2506, 2509, 2512, 2603, 2603a, 2606, 2609, 2609a and
  2609b.
- **Not contained:** the `2606a` hotfix. It was released from a branch of 2606 that the fork
  never merged. So the update tool's `--merge` path (plan section 4.4) is needed for some
  hotfix tags, not just for brand-new releases.
- **The floor:** whether the adapter builds at older tags is for E12.3 to find out. Until then,
  the update tool refuses tags older than **2412**, about a year of releases.

## Not covered yet

- **Real GameCube and Wii games:** there are none in the repo, and the DOL draws nothing and
  makes no sound. Audio, controllers, discs and the image itself still need a real disc.
- **Wii:** there's no Wii test program yet. That's E12.10's Wii ELF.
- **CHEAT SEARCH:** retroZ doesn't log the memory map the core sets, so whether it reaches
  CHEAT SEARCH is unchecked.
- **macOS:** decision 7's question (does Dolphin's GL backend run under GL 4.1?) needs a Mac.
