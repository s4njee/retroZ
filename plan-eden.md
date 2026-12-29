# Plan: Nintendo Switch with Eden

Add Nintendo Switch 1 games to retroZ's LOAD GAME window and command line. A player with a
checkout runs `python3 tools/install-eden.py` once, then opens a Switch game in retroZ. The
game runs in Eden's own window, and Eden keeps its own settings, controls and saves.

This is milestone **M13**, after [Dolphin (M12)](docs/dolphin-plan.md). IDs, personas, sizes
and the Definition of Done follow [the project plan](plan.md#4-conventions).

---

## 1. Where things stand

- [Eden upstream](https://git.eden-emu.dev/eden-emu/eden) builds a standalone Qt application
  and a CLI frontend, not a libretro core. Dolphin reaches retroZ through a separate libretro
  fork. Eden can follow Dolphin's source and install workflow, but cannot use the same runtime
  integration without a new core port.
- The top-level `eden/` submodule starts at upstream `master` commit `8caacfe80d70`, verified
  on 2026-12-04. `tools/install-eden.py` fetches the checkout's pin and uses Eden's own CMake
  build. A clean-clone test with a small CMake project checks the same install, update and
  rollback commands without compiling Eden in ordinary CI.
- `src/app/App.cpp` dispatches LOAD GAME, recent games, drag and drop, and the command line.
  Switch files reach `src/platform/Eden.cpp`. A fake Eden verifies the handoff with a running
  libretro session under SDL offscreen, X11 and Wayland.
- The pinned Eden build was installed from a plain checkout under a prefix with spaces, then
  booted the generated NRO from both a source-built retroZ and the Linux AppImage. LOAD GAME
  and the recent-games menu were also exercised with the real executable on X11. The AppImage
  still bundles only the existing libretro cores.

## 2. Decisions

1. **Start with an external launch on Linux.** Run Eden as a separate process. Keep retroZ's
   libretro `Session` unchanged. An in-process port would need a maintained adapter, rendering,
   input and lifecycle work of its own. It is not a dependency of this milestone.
2. **Use upstream source and a gitlink as the pin.** A normal retroZ clone or build doesn't
   fetch Eden. The install script updates to the gitlink, never to a moving upstream branch.
   A maintainer can move the pin to a new upstream commit after smoke testing it. No second
   lock file is needed to identify the Eden commit.
3. **Support `.xci`, `.nsp` and `.nro` first.** Route by case-insensitive extension and pass
   the existing file by absolute path. Don't extract ZIPs, stage large images or try to boot
   content that happens to resemble Switch data. Eden reads the file and reports title errors.
4. **Keep ownership clear.** Eden manages its own renderer, BIOS-equivalent setup, keys,
   firmware, controls, cheats and saves. retroZ does not copy any of those files or show its
   in-game overlay over Eden. Eden is neither required nor bundled in retroZ releases in M13.

---

## 3. Epics and stories

### E13.1 Source and checkout installer (M)

**S13.1.1** As a developer, I want the latest upstream source when adding Eden and a
reproducible pin for everyone who clones retroZ.

- [x] Add official Eden as a shallow top-level submodule at `eden/`, at the upstream head
      verified when the submodule was added.
- [x] Verify a clean clone fetches exactly its gitlink with `--fetch-only`, without initializing
      Dolphin.
- [x] Document how to update the pin, smoke test it and revert to the previous commit in
      [Eden maintenance](docs/eden.md).

**S13.1.2** As a player, I want to install Eden with one command from a retroZ checkout.

- [x] Add `tools/install-eden.py`; use an independent `build/eden/` tree and Eden's own CMake
      install rules, defaulting to `~/.local` on Linux. Document required dependencies and the
      `--install-to`, `--build-dir` and `--jobs` options.
- [x] Test an alternate prefix with spaces, an incremental reinstall after a pin change, and
      a rollback using a CMake fixture. The ordinary retroZ build has no Eden dependency.
- [x] Build and install real Eden from a plain clone on a supported Linux host, then launch the
      installed executable.

### E13.2 Find and launch Eden (M)

**S13.2.1** As a player, I want retroZ to find the Eden I installed and tell me what to do if
it can't.

- [x] Check an explicit Eden executable path first, then the installer's default
      `~/.local/bin/eden`, then `PATH`. Keep OS-specific path and process handling in
      `src/platform/`. If a configured path is bad, name that path in the error.
- [x] Document the optional path and its default in `docs/config.md`. If Eden is missing,
      show the install command and where retroZ looked. Existing libretro systems still load.

**S13.2.2** As a player, I want the chosen game to open in Eden without closing retroZ or
losing the state of a game already running there.

- [x] Verify the pinned build's game argument and startup behavior with the real smoke test.
- [x] Spawn Eden directly with an argument vector, and verify paths with spaces, Unicode
      and shell metacharacters arrive as one argument without shell interpretation.
- [x] Prevent rapid repeat actions from starting duplicate child processes. Keep the current
      libretro session intact and pause its emulation, audio and gameplay input while Eden
      is active. After Eden exits, return to the prior retroZ menu or paused game.
- [x] Report launch failures and unexpected exits without leaving retroZ stuck in a paused or
      loading state. Reap the child and release process resources. Closing retroZ must not
      forcibly kill a running Eden game.

### E13.3 Switch files in the loader (M)

**S13.3.1** As a player, I want to start supported Switch files the same way I start other
games in retroZ.

- [x] Recognize `.xci`, `.nsp` and `.nro` without reading the file into memory. The same
      dispatch is used by LOAD GAME, recent games, drag and drop, and `retroz <file>`.
      Only add a recent entry after Eden starts successfully.
- [x] Show an actionable error for missing files or unavailable Eden. Don't add Switch
      content to the libretro core chooser, don't intercept explicit `--core` requests, and
      reject headless/frame-hash operation with a clear message.
- [x] Preserve the existing filters, header detection, ZIP handling and core selection for
      libretro systems. Document which features work in Eden's own window.

### E13.4 Tests, docs and release checks (M)

**S13.4.1** As a developer, I want tests that catch launcher regressions without requiring a
real Switch game, firmware, keys, graphics drivers or an Eden build in ordinary CI.

- [x] Add unit and CLI coverage for Switch extensions, executable resolution and dispatch. Use a
      fake Eden process to check the exact arguments, missing executable, process exit,
      repeated requests and restoration of retroZ's prior state.
- [x] Add a loader regression test. Existing CLI/core tests and GUI goldens pass. No layout
      changed, so no new golden image is needed.

**S13.4.2** As a packager, I want to verify the real launcher and make it clear what comes
with retroZ and what is installed separately.

- [x] Add an opt-in Linux smoke run that uses the installed pin and a generated, redistributable
      homebrew fixture. Keep tests that need user-supplied keys or firmware in a manual checklist.
- [x] Test both a source-built retroZ and the Linux AppImage with a separate Eden install,
      including the environment the AppImage passes to its child.
- [x] Document the setup in README, including where Eden owns its configuration and saves.
      Confirm the release packages still build without Eden and contain no Eden binary,
      Nintendo keys, firmware or commercial content. Track macOS in E13.5 and Windows
      separately once its build, deployment and launch behavior are verified.

### E13.5 Apple Silicon macOS support (M)

**S13.5.1** As a Mac player, I want to build the same pinned Eden and find it from my
existing retroZ app.

- [x] Use the native Apple Silicon toolchain and install the built `eden.app` under
      `~/Applications` by default. Document Homebrew and Xcode dependencies and support an
      alternate install directory for testing.
- [x] Resolve a configured bundle or binary, then check `~/Applications`, `/Applications`
      and `PATH`. Launch the bundle executable directly so retroZ can track Eden's process.
- [x] Verify Cocoa launcher dispatch and restoration of a paused libretro session with the
      automated Mac tests.
- [x] Boot the key-free generated NRO from the installed Mac apps with no explicit Eden path.
      Verified on an Apple M1 Max with macOS 26.6.2.

---

## 4. Exit criteria

- A clean Linux checkout can install the pinned Eden with `python3 tools/install-eden.py`.
  No Eden files or tools are required to build or run retroZ without Switch support.
- LOAD GAME and `retroz <file>` launch supported Switch content in Eden. Missing Eden has
  a useful install message, and the player can return to retroZ without losing a loaded game.
- Launcher tests pass with a fake executable in normal CI. The pinned build passes the
  separate Linux smoke run and the walkthrough in README works on a supported Linux host.

## 5. Order of work

| Step | Epics | Gives |
| --- | --- | --- |
| 1 | E13.1 | A pinned source checkout and a tested one-command install |
| 2 | E13.2 | A small launcher seam and verified Eden invocation |
| 3 | E13.3 | Switch games in the usual retroZ loading flow |
| 4 | E13.4 | Regression coverage, opt-in smoke test and player docs |
| 5 | E13.5 | Apple Silicon source installer, launcher and homebrew verification |

## 6. Risks and open questions

| Risk | Mitigation |
| --- | --- |
| Upstream `master` changes dependencies or breaks builds | Keep the gitlink fixed until a candidate passes the install and launch smoke checks. |
| Compilers or Qt packages on older Linux distributions don't meet Eden's requirements | Link to upstream's [dependency guide](https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/Deps.md) and keep Eden optional. |
| Window focus and controller input vary by desktop | Exercise X11 and Wayland where available. Verify that retroZ doesn't advance or handle game input while Eden has control. |
| The AppImage's library paths affect an external process | Check the packaged launch path and scope any environment fixes to the Eden child. |
| A homebrew sample needs extra system files | Choose and document a redistributable fixture that works at the pin, or split launcher automation from manual boot verification. |

The [Windows x64 installer](docs/eden.md#windows-install-and-smoke-test) verifies
an upstream release and installs it separately. Building the pinned source
revision on Windows, adding content formats, and packaging Eden with a release
remain separate decisions. A libretro port or in-window emulation would need
its own plan.
