# retroZ — Windows backlog

A Windows player should be able to extract a ZIP, open a game, play with a keyboard or
controller, and find the same saves after upgrading. A maintainer should be able to produce
that ZIP from a clean checkout and tell which Windows checks passed before publishing it.

This expands [R4 in the shipping backlog](backlog.md#r4--windows-download) and
[S8.2.1 in the project plan](plan.md#e82-windows-s). It uses the [project's sizes and
definition of done](plan.md#4-conventions). The proposed first target is Windows 10 and 11
x64, with a ZIP first and an optional installer later. R2 sets the supported systems and R3
decides which cores and media components may ship.

## Starting point

The [Windows guide](README-WINDOWS.md) describes the source build tested on one Windows
desktop at commit `7749816`. The delivery row reflects the workflows in that checkout.

| Area | Evidence | Open question |
| --- | --- | --- |
| Build | VS 2022, Ninja and `windows-debug` built retroZ. Nine CTest checks passed. `dolphin_lock` skipped under CTest and passed directly. | Can a clean machine run the extracted release without build tools? |
| Cores | All nine default x64 nightly DLLs loaded. Generated ROMs ran for 120 frames on seven cores. | Which exact builds will ship? SwanStation and Mupen64Plus-Next still need gameplay checks. |
| Gameplay | Mesen displayed the 2048 title screen and completed 120 windowed frames. Automated key presses left the title screen unchanged. | Can a player start a game, move a tile, pause and resume? Reproduce with physical input before assigning a cause. |
| Delivery | [CI](.github/workflows/ci.yml) builds Windows Debug. [Packaging](.github/workflows/package.yml) publishes Linux and macOS artifacts. | Can the same workflow build, test and publish Windows on every release? |

## Order and release gates

| Priority | Epic | Size | Depends on |
| --- | --- | --- | --- |
| P0 · first public preview | W1 Play a game end to end | S | Existing source build |
| P0 | W2 Pin and verify Windows cores | M | R2 and R3 for the final bundle |
| P0 | W3 Build a self-contained ZIP | M | W2 |
| P0 | W4 Test and publish the ZIP | M | W1–W3 |
| P1 · stable release | W5 Preserve player data across upgrades | M | W3 |
| P1 | W6 Make Windows devices and displays reliable | M | W1 |
| P1 | W7 Qualify and support a release | M | W4–W6, R9 and R10 |
| P2 · follow-up | W8 Installer, add-ons and new targets | L | Stable ZIP and the relevant expansion stories |

Start W1 and W2 together. Build W3 against a local staging folder while the bundle contents
are being decided. A preview needs a passing W4 run on the exact ZIP offered for download.
A stable release also needs W7 sign-off. Keep each checkbox open until there is a test,
workflow run or dated manual result to link to it.
Links under `out/` identify evidence files in the workspace that ran the checks.

## Current local Windows candidate

The [development x64 ZIP](out/windows-endpoint-retry/package/retroZ-windows-x64.zip)
with nine pinned cores has SHA-256
`0647baf059ba4026ee160d6036ea9b784fdbb10e7c430df88fd7760ebeec840c`.
It passed all eleven generated game cases and the Windows 11 package smoke run,
including a copied-profile upgrade from the previous local candidate and portable
relocation across the host's C: and E: volumes.
Automated keyboard input moved a tile in NES 2048, paused, resumed, and restored the
exact saved board after a restart.
[Development ZIP receipt](out/windows-endpoint-retry/package-smoke/candidate.log)
· [2048 play log](out/windows-endpoint-retry/host-2048-play.log)
· [Play instructions](README-WINDOWS.md#play-a-game)
The Windows Release suite passed all 17 checks.
[Release test log](out/windows-endpoint-retry/package.log)
· [Earlier Debug test log](out/windows-dpi/debug-suite.log)

The local [0.1.0-rc.3 x64 ZIP](out/windows-rc3/package/retroZ-0.1.0-rc.3-windows-x64.zip)
has SHA-256 `1b58108d4b059e96d7e366a193544da87d15d4d4972c1164f569b541e7e5639d`.
It was built from the local worktree based on `7749816113e82e9c130af0e9af28a4ea44683466`.
It omits cores and uses still images under [the recorded release content policy](#tagged-windows-zip-contents).
All 17 Release tests passed. The Windows 11 host smoke run verified all eleven generated
game cases with separately installed cores, windowed OpenGL, shader fallback, portable
relocation across C: and E:, and a copied-profile upgrade from the
[local 0.1.0-rc.2 ZIP](out/windows-rc2/package/retroZ-0.1.0-rc.2-windows-x64.zip).
[Build and CTest log](out/windows-rc3/package.log)
· [Extracted ZIP smoke receipt](out/windows-rc3/host-smoke/candidate.log)
· [Manual state upgrade log](out/windows-rc3/host-2048-upgrade.log)
· [Offline guest evidence](#offline-rc3-checks-on-windows-10-and-11)

Release gates remain open for clean hardware qualification, hosted publication checks,
R3 bundle approval and a hosted stable signing run. Both requested ROM roots were unavailable
on the test host. PlayStation and N64 remain in Preview pending real-game and controller
checks. The [AMD measurements](#windows-2048-gameplay-soak) cover 60 Hz and 120 Hz.

## Windows 11 x64 verification, 2026-12-28

- W1 reproduced the short-tap issue with Start down and up queued in one poll. The
  Windows library session test now checks the core's press and release, then drives
  pause, resume, state save and close. With pinned Mesen, Enter opened the 2048 board
  and Esc paused and resumed it. The automated arrow presses left the board unchanged.
- W2 pinned all nine DLLs from the stable Libretro 1.22.2 Windows archive. Native
  loading confirmed the API version and gameplay entry points. A corrupt archive and an
  incorrect DLL hash both failed verification without changing installed DLL hashes.
  The lock records versions reported by the binaries. Exact commits for builds that
  report only a version still need confirmation.
- W3 and W4 produced a local ZIP with the launcher, app, cores, Visual C++ runtime,
  shader runtime and notices. On Windows 11 build 26300 with a Radeon RX 9070 XT,
  the extracted ZIP passed the OpenGL, shader, portable save and 120-frame game checks.
  The pinned Snes9x build crashed with the original small synthetic cartridge.
  The revised 64 KiB fixture ran successfully. Keep small SNES ROM compatibility open.
- W4 now has build and verification jobs in the package workflow. The Windows release
  upload is gated by the repository's `RETROZ_PUBLISH_WINDOWS` variable. A hosted
  workflow run, the clean Windows 10 and 11 checks and the bundle approval are pending.
- W5 and W6 verified a portable Genesis battery save after relocation on the same
  drive, concurrent save writers, a reconnect with a virtual SDL gamepad and a long
  Unicode ROM path in the CLI. Physical controller testing is pending. The
  Dolphin lock check passed after removing inherited command-line Git config from its
  CTest environment. The library session test also opens the data-folder prompt and
  returns to the settings screen.
- W7 verified distinct messages for missing core files, invalid DLLs and missing
  dependencies. A test DLL could load its dependency once it was placed in the same folder.
- `/mnt/raid6/roms` and `/RetroPie` were absent in both available WSL distributions.
  Real-game PlayStation and N64 checks, controller-only play and the wider hardware
  matrix still need the ROM share and appropriate Windows machines or devices.

### Follow-up on the same Windows desktop

- Pinned Mesen played 2048 from the command-line and library entry points with sustained
  SDL keyboard events. A virtual SDL gamepad completed the library flow using Guide to
  pause and the east face button to resume. Each run recorded the board before the first
  move, during pause and after another move on resume in `out/windows-gameplay-v7`.
  Single queued arrow taps did not move tiles in this game. The test core observes short
  taps through the libretro input callback. Physical keyboard and Xbox checks are pending.
  [Gameplay test driver](tests/library_session.cpp)
- W2 package verification checks the bundled DLLs and license texts against the lock
  and requires a license, source reference and build identifier for each core. The
  local preview contents still need the R3 distribution decision and exact source
  revisions where Libretro reports only a version.
- The extracted ZIP retained its library and loaded a Genesis battery save, Sega CD BIOS
  and tuned shader after moving from `C:` to a temporary `Z:` mapping. The portable
  settings tests cover state directories and the cached library, and F2/F4 passed with
  the session test core. The ZIP also recovered a battery save from a copied profile
  created by an earlier local build. The previous build was a local candidate.
- The Windows tests confirmed the configured, user and bundled core search order, the
  unwritable data folder message, rejection of a state made by a different core and
  recovery after an SRAM sharing violation. Disk-full and interruption testing are pending.
  The headless cross-drive check left the default profile unchanged. Concurrent desktop
  sessions prevented an isolated comparison during the windowed run.
- All 11 Release CTest checks and the windowed, cross-drive package smoke test passed.
  The ZIP SHA-256 was `7d527dd06326ba6a666e69f5cb70872fabbda431000955590f4a781cf2d9aee9`.
  Package logs are in `out/windows-smoke`.

### Dependency, presentation and recovery checks

- The packager now audits the x64 import tables for both executables and every bundled
  DLL. It stages the referenced Visual C++ runtime files and stages `SDL3.dll` when
  imported. A linked test executable exercised staging and the missing-dependency
  failure, and the audit rejected an x86 DLL. This desktop supplied the Windows system
  DLLs. The clean Windows 10 and 11 checks remain open.
  [Windows package script](packaging/windows/package.ps1)
- The OpenGL checks rendered four starter presets with the packaged runtime at two
  viewport sizes, switched presets and drew the unfiltered image after clearing.
  The extracted ZIP loaded a shader, continued with the runtime removed and displayed
  a library still with the video runtime absent. Manual shader menu verification is
  pending because Windows Security covered the test window.
  [OpenGL shader test](tests/shader_preset_gl.cpp)
- The extracted ZIP restored a Genesis battery save and automatic state after a fresh
  launch from a different drive letter. It restored both from a copy of an earlier
  local build’s profile. The Classic loader and recent-game paths now move with the
  portable folder. The package reported a locked battery save, preserved its prior
  contents and saved again when unlocked. Two overlapping x64 app processes sharing
  one save path left a complete battery file. A Windows writer killed after staging
  a file and before replacement left the original available and a retry succeeded.
  Disk-full testing remains open.
  [Windows package smoke test](packaging/windows/smoke-test.py)
- The library session test dropped a missing Unicode ROM while a game was running.
  The game stayed paused while the library offered **Retry**. The drop loaded after
  the file reappeared. A disconnected SMB share and an offline OneDrive file still
  need Windows desktop tests.
  [Windowed session test](tests/library_session.cpp)
- Candidate `e09a617a197ab90664aef7ab63e8e7ccaef1595c24dea3662dc9d5b43fdd44c5`
  passed all 11 Release CTest checks and the windowed cross-drive smoke test. It was
  built from the working tree at `7749816` and tested on Windows 11 Pro build 26300,
  an AMD Radeon RX 9070 XT with driver `32.0.31044.16`, and a 60 Hz display. The strict
  headless check found no changes to the default profile. The rebuilt app passed all
  three 2048 input runs using sustained keyboard events and a virtual gamepad. Logs
  and captures are in `out/windows-smoke`, `out/windows-presentation-gameplay` and
  `build/windows-release/Testing/Temporary`.

### Core provenance, input and crash reporting

- Seven bundled core build IDs resolved to full source commits in the [core lock](cores.lock.json).
  The package inventory links to each verified commit. Mesen and melonDS DS still report
  only versions, so their source revisions and the R3 distribution decision remain open.
- A short direction press now reaches the next core poll when slowdown or another pacing
  decision produces a draw without a core frame. The regression test also verifies that
  the hotkey view of the tap expires and that pausing discards pending input.
  [Input tests](tests/unit/test_input.cpp)
- The packaged executable distinguishes an x86 DLL from an invalid image and reports
  missing dependencies, missing firmware and failed OpenGL initialization separately.
  A test core raised a controlled Windows exception in the extracted app. Its local text
  report had module-relative stack offsets. With the build-tree PDB temporarily out of the
  search path, the archived PDB resolved the offsets to `Session::runFrame` and
  `App::runHeadless`. [Crash report guide](README-WINDOWS.md#review-a-crash-report)
- Candidate `d0768a88430e318955823c28af0c8c4d80c43bc4b2bfee2f9ce26fd844bef782`
  passed all 12 Release CTest checks and the windowed cross-drive smoke test on Windows
  11 Pro build 26300 with the Radeon RX 9070 XT at 60 Hz. The default profile was
  unchanged during the strict headless run. The rebuilt application passed 2048 from
  the command line and library with simulated keyboard input, and from the library
  with a virtual controller. Logs and captures are in `out/windows-smoke`,
  `out/windows-crash-check` and `out/windows-tap-queue-gameplay`.

### Release promotion and full save-volume checks

- Tagged Windows publication now takes the successful Package run ID, the ZIP checksum
  tested on clean Windows machines and the test record. It matches the run to the tag's
  commit, compares the checksum against the smoke-test receipt and verifies the assets
  after upload. The local fixture exercised mismatched commits and checksums, skipped
  smoke checks, partial uploads and retries. Hosted promotion is pending.
  [Release procedure](docs/packaging.md#qualify-and-publish-a-tagged-windows-candidate)
- The Windows executable from candidate `d0768a88430e318955823c28af0c8c4d80c43bc4b2bfee2f9ce26fd844bef782`
  attempted to replace a Genesis battery save on a disposable 1 MiB WSL share that had
  one 4 KiB block free. It reported the write failure and returned an error, leaving the
  previous save intact byte-for-byte. After space was freed, the same build loaded the
  previous save and wrote the expected new data. Logs are in `out/windows-save-space`.
- The windowed rerun verified saves, BIOS lookup and states after relocation. The strict
  default-profile comparison detected changes to `retroz.log` while existing retroZ
  sessions were logging to that profile. An idle-profile windowed run remains open.
  A quoted Unicode ROM path on a nonexistent `\\localhost` share gave the reconnect
  diagnostic in under a second. A disconnected server and an offline OneDrive file still
  need testing with the library open.

### Cancellable game opening and second-volume relocation

- Windows checks the selected game file off the window thread before starting the core.
  The library offers **Cancel** during the check and **Retry** if opening the file fails.
  The existing game stays paused. The worker test held a check open and confirmed its
  result was discarded after cancellation. The windowed library test restored a missing
  Unicode ROM and loaded it with **Retry** after the local file returned.
  [Worker test](tests/unit/test_game_open.cpp) · [Library test](tests/library_session.cpp)
- The portable package moved from `C:` to a separate NTFS volume at `E:`. The extracted
  program found its library folders and recovered its Genesis battery save, automatic
  state, Sega CD BIOS and shader override. The upgrade test also recovered a save and
  state from an earlier local build. The live default profile check still needs an idle
  Windows profile. Logs are in `out/windows-smoke-second-volume`.
- Candidate `51717d27d43fd35d0716550666fc68c0a6938fbbe26285ae03f2e20b7aac83cc`
  passed 12 Release CTest checks and both windowed relocation runs on Windows 11 build
  26300. The bundled Mesen core ran 2048 for 120 windowed frames. The same homebrew and
  core passed first move, pause, resume and another move from the command line, library,
  Classic loader and SDL file drop. These runs used simulated keyboard input and added a
  virtual SDL controller run from the library. The two requested ROM roots remained
  unavailable from this desktop. Gameplay logs and board captures are in
  `out/windows-game-open-gameplay`.

### Windows audio and wake recovery

- retroZ retries failed audio output when Windows reports a playback device change. It
  pauses the session on a suspend notification and resets frame timing on wake. A game
  paused in the background waits for focus before reopening audio.
  [Windows recovery test](tests/library_session.cpp)
- The Windows recovery test forced the initial output open to fail, then captured PCM
  after a playback-device event and again after simulated suspend, wake and focus events.
  The extracted ZIP also reopened the native WASAPI stream at 48 kHz after posted
  Windows power messages, then completed 240 Mesen frames at an average of 59.521 fps
  against a target of 60.100 fps.
- Candidate `23dc22c5c50bd47ca4da1d6398e8dc097afe0ab941c2a9ba726ddd791ed89fb2`
  passed all 13 Release CTest checks and the windowed portable relocation smoke test
  from `C:` to `E:`. The 2048 library run passed first move, pause, resume and a second
  move with simulated keyboard input. Logs and captures are in `out/windows-recovery`.
  Changing the live default endpoint, unplugging headphones and physically suspending
  the PC still need desktop verification.

### WASAPI output switching on Windows

- Development ZIP `183d11ff224d5b8609ecb4353f2b4861f6eadbfbb7481920b8dc5fc37fab57b2`
  ran the generated square-wave test core through WASAPI on an offline Windows 10
  guest, build 19044. Both the High Definition Audio and USB Audio endpoints used
  Windows drivers. The Windows Sound control panel changed the default output from
  High Definition Audio to USB. Removing the virtual USB device returned the default
  output to High Definition Audio. Process 2528 stayed alive throughout.
- Separate virtual output measurements confirmed the generated tone reached each new
  endpoint. In a three-second sample after removal settled, High Definition Audio
  contained 143,944 matching frames and USB received no further frames. The recorded
  frame rate recovered to 58.517 fps against a 60 fps target in the software-rendered
  guest. The guest's graphics configuration disabled S3 standby. Physical headphone
  and PC suspend checks remain open.
  [Windows routing log](out/windows-wasapi-routing/routing.log)
  · [Signal measurements](out/windows-wasapi-routing/measurements.jsonl)
  · [Windows default endpoint notifications](https://learn.microsoft.com/en-us/windows/win32/api/mmdeviceapi/nf-mmdeviceapi-immnotificationclient-ondefaultdevicechanged)
- The same guest supported S4 hibernation. After starting it from the hibernated
  disk, retroZ reported that Windows suspended and resumed the session. The generated
  tone returned on the High Definition Audio endpoint after unlocking, with process
  2528 still running. Its sampled game speed returned to around 60 fps. The emulated
  graphics and audio path still showed timing misses and stream shortfalls.
  [Hibernation recovery log](out/windows-wasapi-routing/hibernate-resume.log)
- With background pause enabled, Windows task switching silenced the generated
  tone and returning focus restored it in process 2208. Three-second samples
  contained 143,965 matching frames before losing focus, zero in the background,
  and 143,957 after regaining focus. With background pause disabled, the earlier
  run continued playing while Windows Sound had focus.
  [Signal measurements](out/windows-wasapi-routing/measurements.jsonl)
  · [Guest log](out/windows-wasapi-routing/focus-and-resume.log)
- On an offline Windows 10 guest with USB Audio as its sole playback device, the
  preceding build kept queuing audio after the endpoint disappeared. It repeatedly
  cleared a 258–267 ms queue. The first fix closed the stream on
  SDL's removal event, reported a 0.0 ms queue while disconnected, and opened a
  fresh WASAPI stream when Windows detected a new endpoint. The same game process
  returned to 60.004 fps against a 60 fps target and exited normally. Three-second
  captures contained 143,963 of 144,000 matching tone frames before removal and
  143,965 after reconnect. The detached output received no further frames after
  settling.
  [Prior guest log](out/windows-endpoint-recovery/guest-endpoint-sequence.log)
  · [First fix guest log](out/windows-endpoint-fixed/guest-hot-before-retry.log)
- Starting the first fix without any playback device exposed a race. SDL reported
  the new USB device before it was ready as the default, and the game kept running
  silently after that open attempt failed. The current development ZIP retries
  while the game is running. It started with a 0.0 ms audio queue and began playback
  after USB Audio was attached, without relaunching or refocusing the game. The
  three-second capture measured 143,963 of 144,000 matching tone frames. The game
  exited normally.
  [Cold start before retry](out/windows-endpoint-fixed/guest-cold-before-retry.log)
  · [Cold start after retry](out/windows-endpoint-fixed/guest-retry-cold-sequence.log)
- The current ZIP also repeated the live removal and reconnect sequence. The game
  stayed open with a 0.0 ms queue after SDL reported the removal. Playback returned
  on the new device with 142,648 of 144,000 matching tone frames in three seconds.
  The measured speed after reconnect was 59.995 fps against a 60 fps target.
  [Live removal and reconnect](out/windows-endpoint-fixed/guest-retry-hot-sequence.log)
  · [Signal measurements](out/windows-endpoint-fixed/retry-measurements.json)

### Resuming a session from Windows S3 sleep

- The exact core-free RC3 ZIP ran the generated libretro audio test on an offline
  Windows 10 guest, build 19044, under a standard account. The primary Red Hat QXL
  display driver, version 10.0.0.21000, let Windows offer S3. Both trials recorded
  Windows Kernel-Power events 42 and 107 for S3 and QEMU's suspended and running states.
  retroZ logged the suspend and resume in the same process, reopened WASAPI on the
  same virtual USB device, and exited normally. The USB capture received zero frames
  during settled sleep in both trials.
  [Guest log with background pause off](out/windows-s3/playing-s3-sequence.log)
  · [QEMU power states](out/windows-s3/qmp-transitions.log)
- With background pause off, the lock screen was silent and the tone came back after
  unlock in 143,966 of 144,000 sampled frames. With background pause on, the capture
  stayed silent after unlock while another window had focus. Alt+Tab back to retroZ
  restored the tone in 143,976 of 144,000 sampled frames. The two active game windows
  reported 60.000 and 59.950 fps against a 60 fps target after recovery. The guest's
  software-rendered runs still showed intermittent audio queue resets. Physical
  sleep and headphone unplug checks remain open.
  [Guest log with background pause on](out/windows-s3/background-s3-sequence.log)
  · [USB audio measurements](out/windows-s3/measurements.jsonl)
- RC3 reported about 60 fps while the game was paused in the background. The speed
  counter now skips frames and suppresses samples while paused. Development ZIP
  `be552628a868a7c9b9917042e433192c3ef232abb628ef1da6fe8fb1bd1114a5` repeated the S3
  test. With background pause on, the log recorded no speed samples for the 31 seconds
  between wake and audio reopening on refocus. The USB capture was silent until focus
  returned, then recorded 143,033 of 144,000 matching tone frames. The same process
  reached 60.037 fps before exiting normally. The ZIP passed all 17 Windows Release
  tests and the windowed cross-drive smoke test. It also ran 2048 for 120 frames with
  the bundled Mesen core on the Radeon desktop.
  [Retest log](out/windows-s3/fixed-s3-sequence.log)
  · [Comparison](out/windows-s3/verification.log)
  · [Release tests](out/windows-s3/ctest.log)
  · [Package smoke](out/windows-s3/host-smoke.log)
  · [Mesen gameplay](out/windows-s3/host-2048.log)

### Xbox controller input through Windows

- An offline Windows 10 x64 guest, build 19044, enumerated two emulated Xbox 360
  controllers through its Windows device stack. Candidate
  `183d11ff224d5b8609ecb4353f2b4861f6eadbfbb7481920b8dc5fc37fab57b2` opened 2048
  from the Library with the east face button. Start opened the board and the D-pad
  moved a tile. The run removed player one's controller while holding a direction.
  Player two kept its slot, the replacement took player one, and the board stayed
  idle until the replacement moved a tile. Guide did not open the pause menu with
  either SDL's default Windows controller selection or its XInput backend alone.
  [Input log](out/windows-xinput/baseline.log)
  · [Test driver release](https://github.com/nefarius/ViGEmBus/releases/tag/v1.22.0)
- A generated libretro fixture read each Xbox controller's left stick separately
  through XInput and requested rumble on each port. The Windows bus reported the
  strong and weak motor values on the correct controller. After replacing player
  one during strong rumble, the replacement received only the next weak-motor
  request and zero on release. Physical USB and Bluetooth controller qualification
  remains open.
  [Analog and rumble log](out/windows-xinput/baseline.log)
- On Windows, holding **Back** and pressing the **right shoulder button** opens
  the pause menu with gamepad menu controls enabled. Development ZIP
  `f0845d5b43fb131728191ea0d371808f6dda2499048103701a7093541fa0491c`
  passed the 2048 flow on a standard account in the guest. Either button alone
  and the two buttons pressed on different controllers left the game running.
  The chord opened the pause menu, the east face button resumed the same board,
  and another D-pad press moved a tile. The SDL regression on the Windows 11
  host also passed with the new shortcut and with Guide.
  [Windows guest log](out/windows-xinput/shortcut-final-guest.log)
  · [SDL replay log](out/windows-xinput/debug-retake-and-2048.log)
- The Windows SDL regression reproduced rumble continuing while paused and a stale
  motor value reappearing on the next request. retroZ now stops both motors and
  clears the cached values when play pauses or the player disables rumble. The
  regression also checks that an idle controller receives no repeated stop command
  and that a new effect starts with only the motor the core requested.
  [Baseline](out/windows-rumble-lifecycle/rumble-baseline.log)
  · [Passing regression](out/windows-rumble-lifecycle/rumble-fixed.log)
- An offline Windows 10 standard-account run compared the exact baseline and fixed
  ZIPs through XInput with two emulated Xbox 360 controllers. The baseline kept
  both controllers vibrating when the Windows shortcut opened the pause menu.
  The fixed ZIP stopped both, resumed with the east face button and sent a new
  weak-only request to player one. An emulated replacement took player one's
  port and received the next weak request and a stop on release.
  [Windows XInput feedback comparison](out/windows-rumble-lifecycle/xinput-rumble-comparison.log)
- The new ZIP passed the windowed smoke test, including the copied-profile upgrade
  and portable relocation from C: to E:. The Windows 11 SDL virtual controller
  replay used Mesen from that ZIP. It launched the local 2048 ROM from the Library,
  moved a tile, paused and resumed with the Windows controller shortcut, and moved
  another tile.
  [Package smoke](out/windows-rumble-lifecycle/package-smoke/candidate.log)
  · [2048 controller replay](out/windows-rumble-lifecycle/host-2048-controller.log)

### Native Nintendo 64 rendering on Radeon

- On Windows 11 Pro build 26300 with a Radeon RX 9070 XT, driver `32.0.31044.16`,
  the previous ZIP stalled in the AMD OpenGL driver during buffer swap with GLideN64
  and VSync enabled. Both the dynamic recompiler and interpreter reproduced it.
  Mesa and Angrylion each completed 180 frames. The same Radeon hardware also
  completed 180 GLideN64 frames with VSync disabled. retroZ now finishes AMD Windows
  compatibility-context commands before handing the shared texture to the frontend.
  A regression check draws and swaps four frames from a compatibility context and
  confirms pixel positions and OpenGL state.
  [Hang stack](out/windows-n64/amd-gliden64-hang-stack.log)
  · [Mesa check](out/windows-n64/mesa-gliden64.log)
  · [Angrylion check](out/windows-n64/renderer-comparison.log)
  · [VSync isolation](out/windows-n64/amd-vsync-off.log)
  · [Compatibility-context test](tests/hw_render_gl.cpp)
- With the fix, both N64 controller diagnostics completed 240 frames using bundled
  Mupen64Plus-Next `2.8-Vulkan 680e033`, GLideN64, the dynamic recompiler and default
  VSync. The extracted development ZIP reproduced the JoypadTest run from a Unicode
  path. Keyboard input moved the emulated analog X axis to `+080` and released it
  back to center. Pause, resume, window resize and save-state restore all succeeded.
  After resizing, 3,601 swaps averaged 16.665 ms at 60 Hz, with a 23.384 ms maximum
  and zero estimated missed intervals. The run used SDL's dummy audio output.
  [JoypadTest source](https://github.com/meeq/JoypadTest-N64/blob/4ae94192b2155c7aa988bfab61a148803d42d10d/examples/JoypadTest.c)
  · [240-frame runs](out/windows-n64/joypad-fixed.log) and [Controller Test](out/windows-n64/controller-fixed.log)
  · [Extracted ZIP run](out/windows-n64/n64-native-final.log)
  · [Analog input capture](out/windows-n64/native-right.png)
- The development ZIP with the extended Radeon fix replayed both fixtures at
  240 frames with VSync. Both final image hashes matched the earlier run.
  [Retest on the PlayStation candidate](out/windows-ps1/final-n64.log)
- An offline Windows 10 build 19044 guest used the same ZIP, an emulated Xbox 360
  controller over XInput, and the core's Angrylion software renderer. JoypadTest's
  image changed when the left stick moved and returned to the same neutral frame.
  The virtual bus recorded weak motor strength `255` during the button press, then
  zero on both motors within 189 ms of release. An earlier GLideN64 run in the guest
  returned motor feedback, but the captured frames lacked the controller readout.
  [Windows guest input log](out/windows-n64/n64-guest-input.log)
  · [Guest GLideN64 comparison](out/windows-n64/n64-guest-mesa-input.log)
- `/mnt/raid6/roms` and `/RetroPie` were absent from both WSL distributions, and no
  Windows ROM share was mapped. The homebrew tests leave real-game Nintendo 64
  qualification, game saves and physical controller rumble open.

### Native PlayStation disc changes on Radeon

- SwanStation `1.0.0 4d309c0` reproduced the startup stall with an OpenGL 3.3 core
  context on Windows 11 build 26300 and the Radeon RX 9070 XT driver `32.0.31044.16`.
  The same playlist completed 300 frames with timer pacing on Radeon and with
  VSync under Mesa. Applying the Radeon context handoff to core-profile contexts
  let SwanStation run with the default 60 Hz VSync. The OpenGL regression check
  now draws, swaps and verifies frames with both context profiles.
  [Stalled run](out/windows-ps1/playlist-raw-gl.log)
  · [Timer comparison](out/windows-ps1/playlist-raw-timer.log)
  · [Mesa comparison](out/windows-ps1/playlist-raw-mesa.log)
  · [OpenGL test](tests/hw_render_gl.cpp)
- Launching a homebrew two-disc `.m3u` with an empty BIOS directory returned the
  expected error with the firmware filenames and search path. The test used
  MIT-licensed OpenBIOS from SwanStation revision `631f0fb` in an isolated profile,
  under the NTSC-U filename used by the pinned core. A newer OpenBIOS image let the
  core advance frames but displayed black with these fixtures. The older image
  booted both original test discs. These tests leave retail BIOS detection variants,
  memory card writes and real-game qualification open.
  [Missing-BIOS result](out/windows-ps1/final-missing-bios.log)
  · [Exact OpenBIOS image and license](https://github.com/libretro/swanstation/tree/631f0fb31b809e0f889d7c551fe695788e39c1d3/dep/openbios)
- In the extracted development ZIP, hardware OpenGL and VSync showed distinct
  backgrounds for the two discs in a Unicode folder. Pressing Enter reached the
  emulated controller and turned the disc-one test rectangle green until release.
  Eject, select, insert and reset booted the second disc. Pause, resume, F2 and F4
  passed. After returning to disc one, F4 restored disc two's state and selected
  that disc. Reset then booted disc two again.
  [PlayStation run](out/windows-ps1/final-native.log)
  · [Disc one during Start](out/windows-ps1/final-native-disc1-start-held.png)
  · [Disc two after state restore and reset](out/windows-ps1/final-native-disc2-restored-and-rebooted.png)
  · [Fixture hashes](out/windows-ps1/fixture-hashes.txt)

### Tagged Windows version verification

- The local `v0.1.0-rc.1` build reported `0.1.0-rc.1` in About, at the command line
  and in both executables' Windows file properties. The RC package passed all 13 Release
  CTest checks and the extracted windowed smoke test. Its ZIP SHA-256 was
  `f160129ce8f65e07940f4836ff6b469c3c3bad9edc5998326330a16b22e0ed17`.
- Packaging rejected a tag whose numeric version differed from the project version.
  The extracted-package smoke test rejected both a mislabeled ZIP and a candidate
  containing a launcher from a different version. The offline release fixture rejected
  a smoke receipt with a different version even when its ZIP hash matched. Evidence is
  in `out/windows-version-checks`.
  [Tagged package procedure](docs/packaging.md#qualify-and-publish-a-tagged-windows-candidate)
- Windows reported both local RC executables as unsigned. The stable signing decision,
  a hosted tag build and qualification on clean Windows 10 and 11 machines remain open.
- The standard build exposed an intermittent OpenGL test crash across shader instances.
  retroZ now keeps an opened shader runtime loaded for the lifetime of the process, so
  the runtime's worker threads retain their code after the last preset is closed. The
  regression check and full OpenGL suite passed 20 consecutive runs. Packaged rendering
  and fallback with the shader DLL removed also passed.
  [Shader runtime test](tests/shader_preset_gl.cpp)
- Building the standard ZIP after the RC restored `0.1.0` in the executable properties
  and CLI. SHA-256 `564dbd2c366531ef449bbbcb113cab419118e3bf5577c1ab0b3e7ab3203822e1`
  passed all 13 Release CTest checks and the windowed smoke test, including relocation
  from `C:` to `E:`. The local 2048 homebrew passed the library first-move, pause and
  resume test with simulated keyboard input. The requested ROM roots were still
  unavailable.

### Library scans and native folder selection

- Starting a fresh scan or removing a folder can continue while an older scan or artwork
  lookup is blocked. Cancelled results are discarded. Regression tests held a scan open
  through replacement and shutdown, verified only the latest queued refresh ran, and
  closed a view while a thumbnail read was still outstanding.
  [Scan tests](tests/unit/test_library.cpp) · [Thumbnail test](tests/unit/test_library_view.cpp)
- The extracted ZIP indexed a Unicode folder on the Ubuntu WSL share, kept the exact
  cached index while that folder was temporarily removed, and found a second game when
  the folder returned. Mesen ran the local 2048 homebrew for 120 frames from its Unicode
  UNC path. The [signed SMB recovery test](#cancelling-a-live-windows-smb-open) used an
  authenticated Samba share.
- From a fresh profile, the native Windows **Add folder** picker added `Café ROMs`.
  The new 2048 tile launched with bundled Mesen, and the game started, paused and
  resumed with keyboard input. Two short injected arrow presses left the board
  unchanged. The held-key test completed a move before and after resume.
- Candidate `347417ea5e2257f3558b98b56547c15bb5fc4a4eb7926c930219e1c3409d2594`
  passed all 13 Release CTest checks and the windowed package smoke test. Logs and
  held-input captures are in `out/windows-library-io`. Both requested ROM roots
  remained unavailable.
- On the current ZIP, dragging the 2048 homebrew from Windows Explorer into the
  empty Library opened it with bundled Mesen. A Windows 10 standard account
  dragged the file with native mouse input. The log matched the exact Unicode
  folder and filename, Enter opened the playable board, and Alt+F4 exited
  normally. The same ZIP passed quoted long Unicode CLI launch and portable
  relocation from C: to E:.
  [Explorer trace](out/windows-dpi/explorer-drop-final.log)
  · [Long path and relocation smoke](out/windows-dpi/final-upgrade.log)

### Short gameplay taps in 2048

- The Windows trace showed each short arrow tap reaching the focused SDL window and
  producing the correct player-one joypad bit for one Mesen frame. The 2048 board
  stayed still with a one-frame pulse and moved with a two-frame pulse.
- A native Windows Enter tap also reached Mesen for one frame and missed **New Game**.
  Short digital gameplay button presses now span two draws that poll the core.
  The tests cover Start, remapped directions, graphics-only draws, pause and
  controller disconnect. Hotkeys consume the press on the draw that received it.
  [Input tests](tests/unit/test_input.cpp)
- The extracted ZIP opened **New Game** with one injected Windows Enter tap. A
  single `D` press moved right, Escape paused and resumed the same board, and a
  single `A` press moved left. The desktop automation translated the Down arrow
  to keypad 2, so the native run used remapped letter keys. The package's normal
  arrow bindings were exercised with SDL events. The desktop session log is in
  `out/windows-input-trace/final-native/Player data/retroz.log`.
- The Mesen regression run waited for the title to settle, queued one Start tap,
  then checked a tile move, pause, resume and another move. It passed from the
  command line, library, Classic loader and drag and drop. The library also passed
  with sustained keyboard input and a virtual SDL controller. Before and after
  captures are in the `settled-*` folders under `out/windows-input-trace`.
  [Gameplay test driver](tests/library_session.cpp) ·
  [2048 title screen code](https://raw.githubusercontent.com/G42makes/nes_2048/0.1/2048.c#L130-L143)
- Candidate `99003e983de2c6d6378a2f3f89072ac5fcd6583a1823851857951de2dae54c0f`
  passed all 13 Release CTest checks and the extracted windowed package smoke
  test, including portable relocation across drive letters. Logs are in
  `out/windows-input-trace`. The two requested ROM roots were still absent
  from both WSL distributions.

### Windows core source and notice verification

- The Windows bundle now uses the official melonDS DS 1.2.0 x64 release from
  source commit `33c48260402865ef77667487528efd5ca7ce1233`. The lock records
  the ZIP, DLL, and upstream dependency notices. The original Libretro archive
  contained a different DLL with SHA-256
  `e4c3b13ccec6bbea4ea2c0ad6b29d79dd602677c230c6f9acfa3014dc3436739`.
  [Core lock](cores.lock.json) ·
  [Upstream release](https://github.com/JesseTG/melonds-ds/releases/tag/v1.2.0)
- The official DLL ran the generated DS ROM for 120 frames. It also loaded an
  automatic state written by the previous archived DLL, ran another 120 frames and
  saved a new state. The extracted ZIP passed the full Windows smoke test.
- An incorrect archive, DLL or notice hash and a missing source revision each
  failed the fetch without changing installed files. The extracted-package audit
  rejected a missing release link, a missing source-commit link, altered notices
  and an extra DLL. The Linux archive still matches all nine locked hashes.
- Two pairs of simultaneous Windows fetches populated a shared cache with the same
  pinned DLL and notices. Candidate
  `1e2d5c1073eaf55d72cd140e4cdab6f3ff1fe3d0e85415a11e9c81aa12f21632`
  passed all 13 Release CTest checks and the extracted windowed smoke test,
  including relocation and upgrade checks.
- Mesen's archived Windows DLL remains pinned by SHA-256 and reports version 0.9.9.
  Its exact source revision still needs verification. A separate MSVC x64 build of
  [Mesen commit `791c5e8`](https://github.com/libretro/Mesen/commit/791c5e8153ee6e29691d45b5df2cf1151ff416f9)
  passed the 2048 library short-tap checks and loaded an automatic state written by
  the archived build. Two fresh build directories produced the same DLL SHA-256
  `7e0bd4f6c355c9ea8342f2bc0e923a0628e0916e940d8be2fa7216ed21290466`.
  The prototype used the local MSVC toolchain. Logs are in `out/windows-core-provenance`.

### Pinned Windows Mesen build

- The Windows installer and package workflow build Mesen from commit
  `791c5e8153ee6e29691d45b5df2cf1151ff416f9` with the pinned LLVM-MinGW toolchain.
  Builds in separate source paths produced DLL SHA-256
  `efdc0e314cc5661efdb5cd1f8fad9a9289c19030c5e8f3c028d865993c071551`.
  The package records exact source commits for all nine Windows cores. The extracted
  inventory audit rejected a missing Mesen source archive, compiler or commit record
  and rejected altered compiler notices.
  [Core lock](cores.lock.json) · [Build recipe](tools/windows-mesen/CMakeLists.txt)
- Candidate `83afa58ab899c71669b4ecf71413db83551dd69e4b182eb83fe6707bf714f6d2`
  passed all 13 Release CTest checks and the extracted windowed smoke test,
  including portable relocation across drive letters. The packaged Mesen passed the
  2048 short-tap library flow. The extracted executable also restored the archived
  2048 state, ran 120 frames and wrote a new state. Hosted CI and the clean Windows
  10 and 11 runs remain open. Logs and captures are in `out/windows-mesen-source`.

### Windows smoke results and release verification

- Windows smoke receipts list passed, skipped, unavailable and failed checks.
  Both publishing paths verify the receipt against the exact ZIP and require
  a completed run with all required checks passing. The offline promotion tests
  rejected incomplete and failed receipts, skipped or unavailable required
  checks, conflicting outcomes and mismatched artifacts.
  [Receipt verifier](packaging/windows/verify-smoke-receipt.sh) ·
  [Promotion tests](tests/windows_publish_release.py)
- Candidate `4cd9b920dc107a9c2729ea1be3368c9fd1f3a41b6f5ea8a10fcbb8407ea5c24f`
  passed all 13 CTest checks, including `dolphin_lock` with the Windows CTest
  environment fix. Packaging now publishes the CTest JUnit report with its logs
  and available screenshots. The headless smoke receipt for that candidate
  passed the release verifier.
- The same ZIP passed OpenGL, shader, profile upgrade and cross-drive relocation
  checks. Strict windowed profile comparison failed because `retroz.log` changed.
  The log also grew while only the existing desktop sessions were running. The
  windowed rerun passed with that comparison skipped, so idle windowed profile
  verification stays open.
- The bundled Mesen DLL passed the 2048 short-tap flow. An intentional title-screen
  failure with the generated NES loop saved `failed.png`. Logs and screenshots are
  in `out/windows-release-evidence`. The requested ROM roots were unavailable.

### Clean-machine qualification records

- The tagged Windows release workflow requires separate Windows 10 and 11 x64
  records with the same ZIP SHA-256, Package run, source commit and 2048 ROM hash.
  It checks the recorded launcher, first move, pause and resume, Xbox controller,
  and save and reload results. The offline promotion tests rejected missing or
  mismatched records, online or administrator runs, and failed gameplay.
  [Promotion tests](tests/windows_publish_release.py)
- The recorder checks the ZIP and extracts it before the manual session. Its
  command-line stage ran the local 2048 ROM for 120 frames in Windows PowerShell
  5.1 using the bundled Mesen DLL. The live host's filtered administrator token
  failed account preflight, and no clean-machine record was issued. Logs are in
  `out/windows-clean-qualification`.
  [Qualification procedure](docs/packaging.md#qualify-and-publish-a-tagged-windows-candidate)

### Windows touchscreen and fullscreen regression

- The Windows regression reproduced stale touchscreen coordinates during a
  native resize. The core kept seeing the old center point until the mouse
  moved. Touch coordinates now use the current game viewport and drawable
  density at the next core poll. The regression observed the new position
  without a mouse move, released a held touch through pause and simulated
  focus loss, and restored the window size after Alt+Enter fullscreen.
  [Windows session test](tests/library_session.cpp)
- The input tests cover drawable density ratios of 100%, 150% and 200%,
  viewport and density changes during a touch, swapped mouse buttons, and
  release after losing focus. The native Windows run used this host's single
  display at 150% scaling. Physical monitor moves, scaling transitions and
  unplugging still need verification.
  [Input tests](tests/unit/test_input.cpp)
- Candidate `c06fc4ec5de4f4ae4636d8fca2f7b5927fe317bd3f2dc35d0f2f82ce7e94f2ae`
  passed all 14 Release CTest checks and both extracted-package smoke runs.
  Bundled melonDS DS ran the generated DS ROM for 120 windowed frames, and
  packaged Mesen passed the 2048 library short-tap flow. The headless default
  profile check passed. The windowed smoke run skipped that comparison while
  other retroZ sessions were active. Evidence is in `out/windows-pointer`.
- On the current development ZIP, an offline Windows 10 standard account used the
  native cursor on a 1280×800 display at 100% scaling. The rendered fixture had
  four sharp reference pixels, its touchdown was within one unit of the expected
  libretro pointer coordinates, and clicking **Resume** returned to play. The native
  Windows 11 pointer regression passed at 150%, including a stationary touch during
  resize and release after focus loss. A signed virtual display driver installed in
  the disposable guest but reported Device Manager code 31, so that configuration
  exposed one display.
  [Windows 10 guest trace](out/windows-dpi/driver-and-1280x800.log)
  · [Windows 11 pointer regression](out/windows-dpi/native-windows11-150.log)
  · [Virtual adapter error](out/windows-dpi/driver-code-31.png)
- With a 2560×1440 display in the Windows 10 guest, the running development ZIP
  kept the four reference pixels sharp and accepted native touch and **Resume**
  clicks through live changes at 100%, 150%, 200%, 125% and back to 100% scaling.
  A regression test showed that at 200%, the old pause menu placed the center of
  **Back to library** at pixel 496 in a 480-pixel-tall window. The pause menu now
  fits the window height when the requested scale would clip its rows.
  [Windows 10 scale trace](out/windows-dpi/previous-candidate-display.log)
  · [Reproduced clipping](out/windows-dpi/pause-test-baseline.log)
  · [Passing layout test](out/windows-dpi/pause-test-fixed.log)
- The Windows 10 single-display retest used ZIP
  `3118118ffad9419b999f6d42f7cfa75419627e2f09067ade95a3e6d4c1d95088`.
  The 720×480 client passed live scaling, sharp pixel, native touch and **Resume**
  checks from 100% through 200%. Alt+Enter restored the desktop window, and
  Alt+Tab moved focus away and back at 100%. A single desktop capture confirmed
  all four reference colors at the expected viewport after focus returned.
  Touch and **Resume** worked again, and **Back to library** worked at 200%.
  A separate trace captured the reference colors before fullscreen, in
  fullscreen, after restoring the window and after returning focus. The earlier
  post-focus pixel mismatch did not recur. Cross-monitor moves and unplugging
  a monitor remain open.
  [Combined native run](out/windows-dpi/frame-transition-combined.log)
  · [Frame transition trace](out/windows-dpi/frame-transition-trace.log)

### Cancelling blocked opens and checking disc tracks

- A cancelled Windows file check can finish in the background while retroZ checks the next
  game. The worker test kept the first provider blocked until the next check returned.
  [Worker test](tests/unit/test_game_open.cpp)
- The game check follows cue tracks and playlist entries before replacing the current
  game. The windowed regression dropped a cue sheet with a missing Unicode track,
  checked that Retry named the track, and resumed the existing game without a reload.
  [Library test](tests/library_session.cpp)
- Candidate `ff89aec868bd248c3193a17b9add6ca04191a1020d520efb39a5d3d3fa125ac3`
  passed all 14 Release CTest checks and both extracted-package smoke runs. The ZIP
  named the missing Sega CD track and the missing playlist disc in a Unicode folder.
  With the files restored, both ran for 120 windowed frames with bundled Genesis Plus
  GX. Bundled Mesen also ran the local 2048 homebrew for 120 windowed frames. The
  headless default-profile check passed. The windowed check skipped the comparison
  while other retroZ sessions were active. Logs are in `out/windows-disc-open`.
- Both requested ROM roots were absent in Ubuntu and Arch WSL and on the Windows drives.
  [Later OneDrive recovery test](#opening-games-from-windows-cloud-files-placeholders)

### Cancelling a live Windows SMB open

- On Windows 11 build 26300, bundled Mesen ran the local 2048 homebrew from a temporary
  read-only Samba share using signed SMB 3.1.1. Freezing Samba during a cold-file open
  reproduced a UI stall when cancelling. The matching PDB resolved the window thread to
  `CancelSynchronousIo`. The platform helper now queues the cancellation and keeps the
  worker handle valid until that call returns.
- Candidate `01bcd1f4f3daafbd31c431e97c2caf5f0fd497fb6fbe5c8134e7f4729ca83983`
  loaded a local game 0.11 seconds after the next request while Samba was still frozen.
  When Samba stopped, retroZ named the unavailable Unicode UNC path and offered **Retry**
  while keeping the current session. After Windows remapped the restarted share and could
  read the file, **Retry** loaded the same UNC path with bundled Mesen.
- The same ZIP passed all 14 Windows Release CTest checks and both extracted-package smoke
  runs. The headless default-profile check passed. The windowed check skipped that
  comparison while other retroZ sessions were active. Logs and the resolved Windows stack
  are in `out/windows-smb-recovery`.

### Starting retroZ with a ROM on a stalled share

- Launching the preceding Windows ZIP with a quoted UNC path left the window
  unresponsive while Samba was frozen. The matching PDB resolved the window thread to
  `GetFileAttributesExW` in the initial ROM check. Startup now uses the same cancellable
  file check as the library and file drop for interactive Windows launches.
- The Windows test cancelled startup opens from the command line with each frontend
  and from the Explorer launcher, then loaded local 2048 while Samba stayed frozen.
  A separate startup run offered **Retry** for a missing Unicode UNC file and loaded it
  after the file was restored. Tests used the local 2048 homebrew because the requested
  ROM roots were unavailable. Evidence is in `out/windows-startup-open`.
- Candidate `3e1c94ad75ac6f7efbf3232126706f11440d677371f862a64bb175ce6b262493`
  passed those startup checks from the extracted ZIP, all 14 Release CTest checks and
  both package smoke runs. The direct-launch gameplay test with bundled Mesen moved a
  tile, paused, resumed and moved again. Captures are in `out/windows-startup-open/2048-play`.
  The headless default-profile check passed. The windowed run skipped that check while
  other retroZ sessions were active.
- Candidate `2e01496a2aee0593277326e75025a51d0c4581ad76c5b299bdeca808da22891a`
  launched a local 2048 copy from a quoted Unicode `\\wsl.localhost\Ubuntu\tmp\…`
  path. Start and a tile move worked, and the process exited normally. The test
  removed its temporary WSL directory. The two requested ROM roots remain unavailable
  on this host. [WSL ROM log](out/windows-soak/wsl-rom/profile/retroz.log)

### Browsing folders in the Windows Classic loader

- The preceding ZIP froze when Classic **Load Game** opened a remembered folder on a
  stalled Samba share. Its matching PDB resolved the window thread to
  `LoadScreen::refresh` during a file attribute query.
- Classic folder listings and typed-path checks now run in cancellable workers.
  With Samba still frozen, the Windows regression replaced both a remembered remote
  folder and a typed UNC lookup with a local folder and launched 2048. It also restored
  a missing Unicode folder and used Enter to retry its listing and launch 2048 from SMB.
- Unit tests cover closing and reopening a background listing, retrying a missing folder
  and opening a typed file path. The requested ROM roots were unavailable, so these checks
  used the local 2048 homebrew. Evidence is in `out/windows-classic-browse`.
- Candidate `f9d2dd8fe61db436d1034fd43f2bb783b0c64e19c656a5666d605849c5f13ff4`
  passed those SMB checks from the extracted ZIP, including closing a frozen listing
  with Esc and dropping a local ROM. All 14 Windows Release CTest checks and both package
  smoke runs passed. The Classic replay with bundled Mesen moved a tile, paused, resumed
  and moved again. Captures are in `out/windows-classic-browse/2048-play`. The headless
  default-profile check passed. The windowed check was skipped while other sessions ran.

### Keeping a Windows session responsive during battery saves

- Freezing Samba during a Genesis session reproduced a pause freeze in the preceding ZIP.
  The matching PDB placed the window thread in `Sram::save` while opening the save directory.
  Interactive Windows battery writes now use copies of core RAM and run in the background.
  A game switch, close or quit waits for a successful write and can be cancelled.
- With the writable share frozen, the Windows regression kept autosave, pause and resume
  responsive, cancelled a pending game switch and quit, and verified the new save bytes
  after Samba resumed. In a separate run, a Windows file lock preserved the previous save.
  Releasing the lock and choosing **Retry** wrote the new bytes before switching games.
- The worker test covers snapshot ordering across later changes to the main and subsystem
  saves. These checks use the generated Genesis cartridge and local 2048. They cover
  frontend battery writes. Core-managed file I/O still needs separate stalled-storage
  checks. Evidence is in `out/windows-save-recovery`.
- Candidate `8228a3ceeb8d0a83fefd03aa8c1c22a16fb50951aecbc54ae22e26f5c58ee254`
  passed all 14 Windows Release CTest checks and both package smoke runs. The extracted
  ZIP passed the SMB save checks in the library and Classic menus. The bundled Mesen
  gameplay replay verified a 2048 tile move, pause, resume and a second move. The headless
  default-profile comparison passed. The windowed run skipped that comparison while
  other sessions were active.

### Keeping manual state saves and loads responsive

- With the previous ZIP running 2048 on Windows 11, freezing the signed SMB share that
  held the state folder stopped the window from responding to F2 and F4. The matching
  PDB showed the window thread blocked in write and read operations in `StateSlots`.
- Interactive Windows now writes F2 snapshots, reads F4 states and checks F3 thumbnails
  on file workers. The game thread captures and applies core states. A switch, close or
  quit waits for a pending state write. Esc can cancel the transition, a pending load or
  the slot picker. Unit tests cover an F4 queued behind F2, cancellation before restore,
  and a failed F2 after the player selects another slot.
- With Samba frozen, the extracted ZIP cancelled a switch and Quit during F2, cancelled
  F4 or restored after the share resumed, and selected and saved to another slot using
  F3. This also covered cancelling Quit from Classic menus. A Windows lock preserved
  the previous state and kept the game open. After unlock, F2 wrote a replacement that
  F4 loaded.
- The new ZIP loaded a Mesen F2 state from a copy of the preceding local ZIP's profile
  and rejected a Genesis state in an NES slot with a different-core diagnostic. The
  original profile files were unchanged. The packaging checks also reloaded the copied
  Genesis SRAM after restart and confirmed the configured core search order.
- Candidate `33020b7638e0dac05f5662277d60b0c5a45f991421b3cab26e95284b5badc5f8`
  passed all 14 Windows Release tests and the headless and windowed package smoke runs.
  The replay with bundled Mesen started 2048 from the library, moved a tile, paused,
  resumed and moved another tile. The writable SMB battery-save checks also passed
  from this ZIP. The headless default-profile check passed. An active
  retroZ session updated its log during the windowed comparison, so the windowed run
  was repeated with that comparison skipped.
- Neither requested ROM root was mounted in Ubuntu or Arch WSL, so this run used local
  2048 and generated fixtures. Evidence is in `out/windows-state-recovery`.

### Keeping automatic state access responsive

- The manual-state ZIP still froze during automatic save on quit, automatic restore on
  launch and **Start at latest save** when its state folder stopped responding over
  signed SMB. Matching stacks identified the automatic write, the automatic state's
  existence check and the latest-slot timestamp scan.
- Interactive Windows now checks the startup states in the background and waits
  responsively during an automatic write before leaving the game. Closing the window
  while startup checks are pending preserves the prior automatic state. Unit coverage
  verifies this and restores the automatic state and selected slot on a later launch.
- On the extracted ZIP, Esc cancelled a blocked restore. A separate run restored when
  Samba resumed. **Start at latest save** selected slot 8 after recovery, and F2 wrote
  to that slot. Quit drained a pending F2 write before saving the automatic state once.
  Cancelling Quit during an automatic write kept the game open.
- Quitting during the blocked startup read closed the window and preserved the old
  state. In the diagnostic run, the process was still present after six seconds and
  exited cleanly after the share resumed.
- Candidate `e124a43b1dfba39fc2a12e53bf32a9ecb7a87feeca06557457006a94517392b9`
  passed all 14 Windows Release tests, the battery and state recovery regressions, and
  both package smoke runs. The windowed run verified second-drive relocation and recovery
  of a copied automatic state. The bundled Mesen replay started 2048 from the library, moved a tile,
  paused and resumed, and moved another tile. The headless default-profile check passed.
  The windowed default-profile comparison remains open.
- Core-managed file I/O still needs stalled-storage verification. Evidence is in
  `out/windows-auto-state-recovery`.

### Windowed CI checks and normal profile upgrades

- The Windows Package workflow now provisions a pinned Mesa llvmpipe test driver for
  CTest and for the separate extracted-ZIP check. Release promotion requires the
  windowed OpenGL, bundled shader and shader fallback results. The driver stays
  outside the ZIP.
  [Mesa test driver release](https://github.com/pal1000/mesa-dist-win/releases/tag/26.2.8)
- Candidate `5114b2f7f8e784cbcd228b24dc9606584f623bd19dce69bffe97378f4c30d995`
  passed all 14 Windows Release tests with llvmpipe. The extracted ZIP passed
  windowed OpenGL, shaders, fallback, generated-ROM gameplay and second-drive
  relocation with the test driver. The release verifier accepted its receipt, and the
  bundled Mesen replay passed the 2048 first move, pause and resume on the Radeon.
  Evidence is in `out/windows-software-gl` and `out/windows-idle-profile`.
- The previous local build wrote absolute paths for the defaults of a normal profile.
  A blind copy read and wrote states in the original folder. The new build leaves those
  entries unset so the default paths resolve from the active profile.
  An in-place upgrade followed by a copy restored Genesis RAM and the automatic state
  from the copy, preserved the custom screenshot folder and left the original files
  intact. Child processes used separate Windows roaming folders through Windows' normal
  profile lookup. The software OpenGL portable runs left all four files in the
  populated, idle default test profile untouched, including their timestamps.
- The public continuous release lists Linux and macOS assets. Upgrade checks used the
  preceding local Windows ZIP. [Published release assets](https://github.com/s4njee/retroZ/releases/expanded_assets/continuous)
- The ZIP with the workflow's continuous filename passed all 17 Release tests with
  llvmpipe, then passed the extracted smoke run with nine bundled cores and isolated
  player data. The release verifier accepted its exact ZIP and receipt and rejected
  an interrupted receipt, skipped windowed OpenGL and a different ZIP digest.
  This was a local run of the build, smoke and pre-upload checks. Verification of
  uploaded release assets remains open.
  [Continuous ZIP](out/windows-release-routing/continuous/retroZ-continuous-windows-x64.zip)
  · [Build and smoke log](out/windows-release-routing/continuous-build-and-smoke.log)
  · [Release gate log](out/windows-release-routing/continuous-release-gate.log)
- GitHub Actions built and smoke-tested the development ZIP, tested the installer and
  uploaded `windows-app` on `shipping/r4-windows`. That run used the shipping branch's
  combined Windows job.
  [Shipping branch Windows job](https://github.com/s4njee/retroZ/actions/runs/52303563722/job/161756178106)
- Draft PR #4 passed the separate Windows build and extracted ZIP smoke jobs at
  `decd632695d3c1ad6b1fad49d9b52f1b61792714`. The build uploaded the ZIP and checksum
  as `windows-x64-1`. The smoke job verified ZIP SHA-256
  `6dacda60fbcb349398b131ecda9535a17d49af964d0458393ee60a6f6ee05d85` and ran all eleven
  generated games with the expected core paths from the extracted package on
  Windows Server build 26100. Windowed OpenGL, shaders and fallback, portable save
  relocation and default-profile checks passed. The job retained its receipt and test
  logs as `windows-x64-smoke-logs-1`.
  [Hosted package build](https://github.com/s4njee/retroZ/actions/runs/52511823920/job/162459281031)
  · [Hosted smoke run](https://github.com/s4njee/retroZ/actions/runs/52511823920/job/162465925799)
  The next PR run passed both Windows jobs, the macOS and Linux packages, and
  the four Linux distribution checks.
  [Passing PR package run](https://github.com/s4njee/retroZ/actions/runs/52514330867)
- The downloaded Actions artifact and the ZIP inside it matched their recorded
  SHA-256 digests. On the Radeon desktop the same ZIP passed the windowed smoke
  suite with native OpenGL, including portable relocation from the C: volume to
  the E: volume and default-profile isolation.
  [Desktop package smoke receipt](out/windows-hosted/pull-request-artifact/Radeon-smoke/candidate.log)
- The Windows Debug job on that PR reached CTest using the runner's OpenGL 1.1
  driver. Four windowed tests timed out and the OpenGL suite skipped. The x64 CI
  job now provisions the pinned Mesa driver used by Package. Running Debug CTest
  with that driver passed all 17 tests on both the Windows workstation and the next
  hosted Debug run.
  [Hosted Debug diagnostics](https://github.com/s4njee/retroZ/actions/runs/52511823913/job/162459388088)
  · [Local Debug tests with Mesa](out/windows-hosted/debug-with-ci-mesa.log)
  · [Passing hosted Debug run](https://github.com/s4njee/retroZ/actions/runs/52514331290/job/162467630092)
- Package artifact names now carry the attempt that produced them. In the local workflow
  checks, a smoke-only retry used the earlier ZIP and a full rebuild kept both copies.
  Promotion used the newest smoke execution and its recorded ZIP. The offline fixtures
  rejected a skipped retry and an artifact from a different attempt with different bytes.
  Tag retries accepted completed Linux and macOS releases. A retry for an older `main`
  commit skipped continuous publication.
  [Workflow routing](out/windows-artifact-attempts/workflow-routing.log)
  · [Promotion fixture](out/windows-artifact-attempts/promotion.log)
  · [Publication retry fixture](out/windows-artifact-attempts/publication-retry.log)

### Opening games from Windows Cloud Files placeholders

- A disconnected test sync root on NTFS returned Windows error 362 when retroZ
  tried to read its online-only ROM. The previous ZIP named the unavailable
  file and offered Retry. After the provider returned the ROM bytes, the window
  still froze on a sibling patch lookup. Its PDB resolved the window thread to
  `findPatch` in `openContent`.
- Interactive Windows launch checks now read nearby patch files on the cancellable
  worker. A blocked lookup can be cancelled before switching games. Regression
  tests cover applying the prepared patch, keeping a previously empty result, and
  matching a replacement archive member chosen by a core override.
- The extracted ZIP opened the Unicode placeholder from a quoted command line,
  the Library tile, drag-and-drop and the Classic loader. Both list views kept
  the ROM online-only until the player chose to open it. The tests cancelled a
  delayed download and a delayed patch lookup, and loaded a local game before the
  provider resumed. Retry after reconnecting also hydrated an offline track named
  by a cue sheet and ran the generated Sega CD fixture.
- The offline test used Windows Cloud Files with a temporary provider. Logs and the
  resolved baseline stack are in `out/windows-cloud`.
  [Windows Cloud Files API](https://learn.microsoft.com/en-us/windows/win32/cfapi/build-a-cloud-file-sync-engine)
- Candidate `613dcbe5ad9c93db4ba60e87b95d242362e067550caf51f5eabfc927333d8199`
  passed all six native Cloud Files cases from the extracted ZIP, all 14 Windows
  Release tests and the combined headless and windowed smoke checks. The updated
  ZIP also passed profile migration and the 2048 play, pause and resume replay
  with bundled Mesen.
- The personal OneDrive client's Files On-Demand provider marked a generated Unicode NES
  cartridge online-only. With candidate
  `2e01496a2aee0593277326e75025a51d0c4581ad76c5b299bdeca808da22891a`, the Library listed
  it and displayed **Download and play** while the file still required recall. After
  confirmation OneDrive hydrated the ROM, bundled Mesen ran it, and the window stayed
  responsive. The downloaded bytes matched the fixture. The temporary ROM and folder
  were removed. The real provider was online for this run.
  [OneDrive Library log](out/windows-soak/onedrive/library-profile/retroz.log)
  · [Files On-Demand commands](https://learn.microsoft.com/en-us/onedrive/files-on-demand-windows)
- On Windows 11 build 26300, the exact hosted PR ZIP with SHA-256
  `6dacda60fbcb349398b131ecda9535a17d49af964d0458393ee60a6f6ee05d85` listed a generated
  Unicode NES cartridge while it was still online-only. The test closed the personal
  OneDrive sync client before confirming the download. retroZ named the file and offered
  **Retry** while the window responded to Windows messages. The cartridge still required
  recall. After restarting OneDrive, **Retry** hydrated the file and launched it with bundled
  Mesen. The hydrated bytes matched the fixture. The test left OneDrive running and removed
  its generated file and folder.
  [Offline OneDrive and Retry log](out/windows-soak/onedrive-unavailable/5bb63c2c/profile/retroz.log)

### Windows reduced motion in the Library

- The candidate executable played a generated preview with the test video DLL and the
  Windows client-area animation setting enabled. Turning animations off for the session
  stopped the preview in the visible Library. Restoring the original setting resumed the
  same preview. Windows reported the original setting after the test.
  [Library log](out/windows-soak/reduced-motion/profile/retroz.log)
  · [Windows animation setting](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-systemparametersinfow)

### Retrying VSync after returning to the window

- During the WSL launch check, the concurrent Radeon soak fell back from VSync to
  timer pacing. A separate Windows regression deliberately disabled the graphics
  swap interval during play. It observed the timer fallback and reproduced the lack of
  a VSync retry on focus gain. Windows now retries when the game window regains focus,
  is shown, or is restored. The Radeon regression observed the retry after switching
  to the timer and passed.
  [Before the fix](out/windows-soak/pacing-regression-baseline.log)
  · [After the fix](out/windows-soak/pacing-regression-fixed.log)
- The fix ZIP, SHA-256 `d8f31e3544d62e45c7b5dcf7ecafb241b1a72190fd4bb05508f1eadd792fba11`,
  passed all 14 Windows Release tests and the combined windowed, headless, shader,
  relocation and profile-upgrade checks. The two-hour measurement uses the earlier
  candidate and its original executable.
  [Fix ZIP smoke receipt](out/windows-pacing-restore/profile-check/isolated/candidate.log)

### Restoring the Windows window inside the desktop

- The Windows pointer regression created an oversized native window and sent a display
  mode change. The baseline left part of the window outside the display work area.
  retroZ now fits the window and its frame to the work area after a display mode change,
  display removal or return from fullscreen. The regression passed with simulated
  mode changes and display removal, along with the existing pointer and fullscreen
  checks on Windows 11 at 150% scaling.
  [Before the fix](out/windows-display-recovery/pointer-baseline.log)
  · [Passing regression](out/windows-display-recovery/pointer-fixed.log)
- The extracted development ZIP passed all eleven generated game cases, the windowed
  shader checks, copied-profile recovery and portable relocation from C: to E:.
  The Windows 10 guest's stock display driver exposed a fixed resolution in both
  firmware configurations. Physical monitor moves and unplugging remain open.
  [Package smoke receipt](out/windows-display-recovery/package-smoke/candidate.log)
  · [Guest resolution check](out/windows-display-recovery/guest-large-display.log)
- The offline Windows 10 guest also compared the exact baseline and fixed ZIPs
  through Alt+Enter. Both started with an oversized window and entered fullscreen.
  The baseline restored the 2580×1460 frame outside the 2560×1400 work area.
  The fixed ZIP restored the entire frame inside that work area and accepted pause
  and resume after leaving fullscreen.
  [Windows 10 fullscreen comparison](out/windows-display-recovery/guest-fullscreen-recovery.log)
- On the Radeon desktop the fixed ZIP launched 2048 with bundled Mesen. Automated
  input moved a tile, paused and resumed, saved with F2 and restored the exact
  board with F4 after restarting retroZ.
  [2048 gameplay and restart log](out/windows-display-recovery/host-2048-play.log)

### Moving between Windows displays with different scaling

- An offline Windows 10 build 19044 guest used its 1280×800 primary display and a
  2560×1440 secondary QXL display. Windows verified the QXL driver's Microsoft-signed
  catalog. The guest used the exact local RC3 ZIP and Mesa llvmpipe.
  [Guest driver log](out/windows-multi-display/driver-install.log)
  · [SPICE multi-monitor configuration](https://www.spice-space.org/multiple-monitors.html)
- The game window moved between 100%, 150% and 200% scaling. All four reference
  pixels stayed sharp, the test core received each touch coordinate within one
  unit, and native cursor clicks hit **Resume** at each scale. Alt+Enter entered
  and left fullscreen on the second display. After the Alt+Tab animation, the
  window returned to its original client size and DPI with working input.
- With the session playing on the second display, QEMU ejected the QXL adapter.
  Windows moved the same retroZ process to the remaining display. The whole
  frame fit the 1280×760 desktop work area, and the pixel, touch and **Resume**
  checks passed again. The same checks passed when the adapter was removed
  during fullscreen play. In that run the game recovered to a 1280×720 client
  on the surviving display. Physical monitor moves and unplugging remain open.
  [Mixed-DPI and removal log](out/windows-multi-display/multi-display.log)
  · [Fullscreen removal log](out/windows-multi-display/multi-display-fullscreen.log)
  · [Second display before removal](out/windows-multi-display/win10-second-display.png)
- QEMU 10.2.1 exited when the removed adapter was reinserted into its old PCI
  slot. The fullscreen removal run used a new disposable guest process with the
  adapter present at startup.
  [QEMU reinsertion log](out/windows-multi-display/qemu-reinsert.log)

### Windows 2048 gameplay soak

- A 7,210.083-second run started at 23:00:37 UTC on 2026-12-28 from candidate
  `2e01496a2aee0593277326e75025a51d0c4581ad76c5b299bdeca808da22891a`. The candidate
  was built from local changes based on
  `7749816113e82e9c130af0e9af28a4ea44683466`. Windows 11 Pro build 26300, Radeon RX 9070 XT driver
  `32.0.31044.16`, 60 Hz display, OpenGL and WASAPI. Mesen 0.9.9 revision
  `791c5e8153ee6e29691d45b5df2cf1151ff416f9` ran local 2048 homebrew with SHA-256
  `ceccf5cddee3627c09472f861b1ca2eb3088a833b98849a563c12cf380daf911`.
- A Windows keyboard message started the board and moved a tile before measurement.
  The isolated profile sent silent samples through the real WASAPI stream. After
  76 full minutes of VSync the app switched to timer pacing during the concurrent
  WSL launch check. Of the 119 full timing windows, 76 used VSync and 43 used the timer.
  Across 428,675 swaps the mean interval was 16.657 ms and the worst was 154.487 ms.
  The logger estimated 933 missed intervals and counted 114 SDL stream shortfalls
  through the last full timing window. The host also ran package and VM checks.
- Across 482 samples, private memory started at 268.4 MiB and ended at 255.6 MiB.
  The harness captured the active board at the end and the process exited normally.
  [Run log](out/windows-soak/amd-60hz-run.log)
  · [Timing and audio](out/windows-soak/amd-60hz-run/profile/retroz.log)
  · [Memory samples](out/windows-soak/amd-60hz-run/memory.csv)
  · [Summary](out/windows-soak/amd-60hz-run/statistics.json)
- Windows reported 60 Hz as the highest mode at 3840×2160 and listed 120 Hz
  and 144 Hz at 2560×1440. After the soak, the fix ZIP
  `d8f31e3544d62e45c7b5dcf7ecafb241b1a72190fd4bb05508f1eadd792fba11` played 2048
  for 78 seconds at 2560×1440 and 120 Hz. Timer pacing averaged 60.101 fps against
  the core's 60.100 fps target. The first full minute reported seven estimated missed
  intervals and zero SDL stream shortfalls. The test restored 3840×2160 at 60 Hz.
  The AMD driver reported FreeSync unavailable at both refresh rates. VRR remains open.
  [Display mode inventory](out/windows-soak/display-modes.log)
  · [AMD driver query](out/windows-soak/freesync.log)
  · [120 Hz run](out/windows-soak/amd-120hz-run/profile/retroz.log)

### Clean Windows 10 runtime check

- An offline Windows 10 Enterprise LTSC Evaluation 21H2 x64 guest, build 19044, had
  no Visual Studio, developer PATH, previous retroZ profile or system
  `vcruntime140.dll`. A standard user extracted candidate
  `2e01496a2aee0593277326e75025a51d0c4581ad76c5b299bdeca808da22891a` into a Unicode
  path. The executable reported version 0.1.0 and ran all ten generated game cases
  for 120 frames with the expected DLLs inside the extracted ZIP. The package
  build inspected every executable and bundled DLL's imports.
- The guest's Microsoft Basic Display Adapter offered OpenGL 1.1. The stock run
  reported the OpenGL 3.3 requirement and exited. With Mesa llvmpipe supplied
  separately on the test disc, the package launcher opened 2048. Automated
  keyboard messages moved a tile, paused and resumed, and verified that F4
  restored the exact board saved by F2. The app exited normally. W4 still needs
  physical input and graphics-capable Windows qualification.
  [Windows 10 qualification log](out/windows-clean-vm/win10-qualification.log)
  · [Windows import report](build/windows-release/Testing/Temporary/WindowsImports.log)
- The same ZIP passed the host's combined headless, windowed and shader smoke checks,
  cross-drive relocation and upgrade from the previous local build. The package verifier
  accepted the receipt. The isolated, populated default profile's four files kept their
  original timestamps and contents. [Package receipt](out/windows-soak/package-profile/isolated/candidate.log)
- The VSync fix ZIP `d8f31e3544d62e45c7b5dcf7ecafb241b1a72190fd4bb05508f1eadd792fba11`
  passed the same offline standard-user checks. All ten generated game cases ran from
  the extracted cores. The stock adapter reported the required OpenGL version, and
  the separate Mesa driver let the launcher pass the 2048 first move, pause, resume
  and F2/F4 board restoration. [Fix ZIP qualification log](out/windows-clean-vm/win10-latest-qualification.log)
- Tagged candidate `7be705d6b12091a0e4bf3cc6e5d0197e57c4d521d0190de6320bfcb37c40629b`
  passed eleven offline game cases with separately installed cores, including the
  32 KiB LoROM. With Mesa software OpenGL, the launcher passed the 2048 first move,
  pause, resume, F2/F4 board restoration and normal exit under the standard user.
  [Tagged Windows 10 run](out/windows-clean-vm/win10-tagged-qualification.log)

### Clean Windows 11 runtime check

- An offline Windows 11 Enterprise LTSC Evaluation 24H2 x64 guest, build 26100.1742,
  reached first-run setup from its installed disk. Setup created the standard test
  account, then showed **Why did my PC restart?** and requested a network connection
  for an update. The offline retry returned to the same screen. Audit Mode opened a
  desktop and a subsequent restart let the standard test user sign in directly.
  [Guest setup screen](out/windows-clean-vm/win11-oobe-2025.png)
  · [Windows Audit Mode](https://learn.microsoft.com/en-us/windows-hardware/manufacture/desktop/boot-windows-to-audit-mode-or-oobe?view=windows-11)
- The standard user verified and extracted candidate
  `d8f31e3544d62e45c7b5dcf7ecafb241b1a72190fd4bb05508f1eadd792fba11`
  offline into a fresh Unicode path. The guest had no Visual Studio or system
  `vcruntime140.dll`. All ten generated cases ran for 120 frames with the expected
  bundled DLLs. The stock display adapter, driver `10.0.26100.1`, reported OpenGL 1.1
  and the app explained the 3.3 requirement. Separate Mesa llvmpipe software OpenGL
  ran 2048 for 120 windowed frames.
- The first automated play attempt sampled early during the game transition in the
  software-rendered VM. The retry used a 480×360 window and allowed extra time for
  the core to draw. The packaged launcher passed the first tile move, pause and
  resume, F2/F4 board restoration and normal exit. Dated physical hardware
  qualification and ordinary first-run setup are still open.
  [Windows 11 runtime and play log](out/windows-clean-vm/win11-audit-qualification.log)
- Tagged candidate `7be705d6b12091a0e4bf3cc6e5d0197e57c4d521d0190de6320bfcb37c40629b`
  passed the same checks after signing in directly as the standard test user. All eleven
  generated cases ran from the separately installed cores. The packaged launcher with
  Mesa software OpenGL opened 2048, moved a tile, paused and resumed, restored the saved
  board with F2/F4 and exited normally. [Tagged Windows 11 run](out/windows-clean-vm/win11-tagged-qualification.log)

### Offline checks of the hosted Windows ZIP

- The offline x64 guests extracted the exact PR #4 ZIP as standard users into a
  fresh path containing a space and `é`. Windows 10 LTSC build 19044 and Windows
  11 LTSC build 26100 verified archive SHA-256
  `6dacda60fbcb349398b131ecda9535a17d49af964d0458393ee60a6f6ee05d85` and ran the
  eleven generated cases for 120 frames each with the bundled cores. Both guests
  lacked a network adapter, Visual Studio and a system `vcruntime140.dll`.
- Microsoft Basic Display Adapter drivers `10.0.19041.868` and `10.0.26100.1`
  triggered the OpenGL upgrade message. The 2048 window ran with Mesa 26.2.8
  llvmpipe and dummy audio. From the Library, automated keyboard input moved a
  tile, paused and resumed the game, and saved it with F2. F4 restored the exact
  board after restarting retroZ.
  [Windows 10 log](out/windows-hosted/offline-guests/win10-qualification.log)
  · [Windows 11 log](out/windows-hosted/offline-guests/win11-qualification.log)
  · [Hosted ZIP smoke run](https://github.com/s4njee/retroZ/actions/runs/52511823920/job/162465925799)

### Offline RC3 checks on Windows 10 and 11

- Both disposable x64 guests verified the exact RC3 ZIP checksum before extracting it
  into a new path containing spaces and `é`. Windows 10 LTSC build 19044 and Windows
  11 LTSC build 26100 ran under standard accounts with no network adapter, no Visual
  Studio and no system `vcruntime140.dll`. Both ran the eleven generated games for
  120 frames each with the same separately installed cores as the host smoke run.
- The Microsoft Basic Display Adapter drivers `10.0.19041.868` and `10.0.26100.1`
  triggered retroZ's OpenGL upgrade message. Mesa 26.2.8 llvmpipe let both guests run
  the 2048 command-line preview at 64 Hz virtual refresh. The Launcher also opened
  2048 from its Library tile on each guest. Automated keyboard input moved a tile,
  paused and resumed play, and verified that F4 after restarting retroZ restored a
  byte-for-byte match of the saved board screenshot. The gameplay tests used dummy audio.
  [Windows 10 log](out/windows-rc3/win10-qualification.log)
  · [Windows 11 log](out/windows-rc3/win11-qualification.log)
  · [Offline verification summary](out/windows-rc3/offline-verification.log)
- On Windows 11, trying the Mesen state with the test core displayed
  **STATE 0 NEEDS A DIFFERENT CORE**. The same session closed normally and the state
  hash stayed unchanged.
  [Windows 11 message](out/windows-rc3/win11-different-core.png)
  · [State check log](out/windows-rc3/win11-different-core.log)

### Offline RC3 controller-only gameplay

- Windows 10 build 19044 and Windows 11 build 26100 replayed 2048 on the same RC3
  ZIP with the same pinned Mesen DLL. Both offline standard accounts opened the
  Library with the Windows launcher and played through it using an emulated Xbox
  360 controller through the Windows driver. The D-pad moved a tile before and
  after Back and the right shoulder button opened the pause menu. Configured
  controller hotkeys saved the board and restored the same screenshot byte for
  byte, including in a new retroZ process. Both processes exited normally on each
  guest. These runs used Mesa llvmpipe and dummy audio.
  [Windows 10 controller log](out/windows-rc3-controller/win10-controller.log)
  · [Windows 11 controller log](out/windows-rc3-controller/win11-controller.log)
- Windows 11 LTSC opened a missing `ms-gamebar` message before the first game
  could receive controller input. Dismissing the Windows message and returning focus
  to retroZ let the controller complete the run. Physical controller qualification
  remains open.
  [Windows message](out/windows-rc3-controller/win11-xbox-game-bar.png)
  · [Signed test driver install](out/windows-rc3-controller/win11-driver-install.log)

### Offline RC2 checks on Windows 10 and 11

- The RC2 ZIP matched its recorded checksum in offline Windows 10 LTSC
  build 19044 and Windows 11 LTSC build 26100 guests. Each run used a standard
  account with a fresh profile, no Visual Studio and no system `vcruntime140.dll`.
  The app reported `0.1.0-rc.2` and ran all eleven generated cases using separate
  x64 core DLLs, including Sega CD with its test BIOS. An initial Windows 10 verifier
  rejected the checksum before extraction. The rerun checked the archive against
  the independently recorded expected SHA-256 and passed.
- Both Microsoft Basic Display Adapter drivers (10.0.19041.868 and 10.0.26100.1)
  returned OpenGL 1.1 and triggered the driver update message. With Mesa 26.2.8
  llvmpipe, both ran 2048 for 120 frames at the same reported 64 Hz virtual refresh.
  The launcher then opened 2048 with Mesen on each guest. Automated keyboard input
  verified a changed board, pause and resume, and F2/F4. The harness closed the game,
  started a fresh process from the same launcher and profile, and matched the
  restored board to the saved screenshot byte for byte on both guests.
  [Windows 10 log](out/windows-rc2/win10-qualification.log)
  · [Windows 11 log](out/windows-rc2/win11-qualification.log)
- The same ZIP passed the launcher, move, pause, resume and F4-after-restart checks
  on the Windows 11 Radeon RX 9070 XT desktop at 60 Hz with native OpenGL.
  The gameplay runs used automated keyboard input and dummy audio. Clean hardware
  and physical controller checks remain open.
  [Radeon desktop gameplay log](out/windows-rc2/host-2048-play.log)

### Tagged Windows ZIP contents

- The repository's [R3 package audit](https://github.com/s4njee/retroZ/commit/292498e62c387968a5918133a7bc268e2f6894c7)
  records the core-free tagged distribution and still-image policy. The Windows packager
  applies it for stable and release-candidate tags. Development builds still produce the
  nine-core local preview. Approval to publish a bundled development ZIP remains open.
- Local candidate `037c7d707124871144a15bd1b0786ba27bdbd10990ad445e06d59cbaca9d542e`
  passed all 14 Release tests and the complete extracted ZIP smoke run. With a fresh
  profile it first told the player where to install Mesen, then ran all ten generated
  cases, shaders and portable relocation after installing the pinned test cores separately.
  The Radeon workstation started 2048, moved a tile and closed normally with the same ZIP.
  Repacked test archives with an injected libretro DLL or video runtime failed before launch.
  [Tagged package receipt](out/windows-core-free/tagged-smoke/candidate.log)
  · [2048 run](out/windows-core-free/2048.log)
- The tagged library rendered a generated still for a game with a video entry. The
  observed window showed both fixture colors and logged the absent video runtime.
  Tagged promotion now requires passing layout and still-image checks and ties both
  offline records to the Mesen DLL used by the smoke job. Local promotion fixtures
  rejected missing evidence and a different Mesen digest.
  [Library capture](out/windows-core-free/still-check/library-still.png)
  · [Promotion policy tests](tests/windows_publish_release.py)
- Snes9x 1.63 crashed on the original 32 KiB LoROM fixture. The compatibility fix
  from [the Windows shipping branch](https://github.com/s4njee/retroZ/commit/8e1fec9855b89250efd6808de70ba3f67f7323b5)
  gives its header probes backing storage for both locations and preserves the cartridge
  byte count. The regression runs both the 32 KiB and 64 KiB cartridges in package smoke.
  Candidate `7be705d6b12091a0e4bf3cc6e5d0197e57c4d521d0190de6320bfcb37c40629b`
  passed all 14 Release tests and all eleven generated game cases.
  [Original crash log](out/windows-core-free/small-snes/baseline.log)
  · [Fixed candidate receipt](out/windows-core-free/snes-fixed/smoke/candidate.log)
  · [Retested library still](out/windows-core-free/snes-fixed/still-check/library-still.png)
  · [Retested 2048 play](out/windows-core-free/snes-fixed/2048.log)

## W1 — Play a game end to end

**SW1.1** As a player, I want the controls to work from the library through the first move.

- [x] Follow [the NES homebrew check](README-WINDOWS.md#verify-with-nes-homebrew) with a fresh
      profile. Launch 2048 from the command line and again from the library. Press Enter on
      **New Game**, move a tile, press Esc, resume and make another move. Record the board
      before and after. [Automated gameplay evidence](#short-gameplay-taps-in-2048)
- [ ] Repeat the 2048 sequence with a physical keyboard and an Xbox controller.
      [Windows controller evidence](#xbox-controller-input-through-windows)
      · [Offline RC3 controller tests](#offline-rc3-controller-only-gameplay)
- [x] If a step fails, compare a held key with a short tap. Trace window focus, SDL events,
      player 1 bindings and the joypad state Mesen reads. Check whether the automation releases
      a key between frame polls. Fix the failing layer and add a regression test there.
      [Short-tap evidence](#short-gameplay-taps-in-2048)
- [x] Run the library → game → pause → resume → close flow on Windows with the test core.
      Wait for each screen or core input acknowledgement before sending the next action.
      Assert that the core sees both the press and the release. [Session test](tests/library_session.cpp)

## W2 — Pin and verify Windows cores

**SW2.1** As a packager, I want a repeat build to select the same DLLs.

- [x] Add a `windows-x86_64` source to [cores.lock.json](cores.lock.json). Inventory the
      stable Windows archive against the nine defaults and record its URL, member directory,
      archive hash and per-DLL hashes. Pin the official melonDS DS asset and record the
      verified source revisions. [Windows core evidence](#windows-core-source-and-notice-verification)
- [x] Qualify a Windows Mesen replacement from a pinned source commit and integrate it
      into the Windows bundle. [Windows Mesen evidence](#pinned-windows-mesen-build)
- [x] Exercise [fetch-cores.py](tools/fetch-cores.py) with `--platform windows-x86_64`,
      `--out` and `--licenses`. Check x64 architecture and libretro entry points. Test a
      cold fetch, a cached fetch, a damaged archive and a wrong DLL. Failed verification must
      leave the last working set intact.
- [x] Generate the core inventory and licenses from the locked set. Fail package verification
      for a missing license, source reference or unexpected DLL. Document the verified
      command and the nightly override. [Windows guide](README-WINDOWS.md#install-the-default-libretro-cores)
- [ ] Record the R3 distribution approval for the Windows bundle before enabling publication.

## W3 — Build a self-contained ZIP

**SW3.1** As a player, I want to unzip retroZ and launch it from Explorer.

- [x] Add one documented PowerShell entry point under `packaging/windows/` for local builds
      and CI. Build `windows-release`, run CTest, and stage `retroz.exe`, required runtime
      DLLs, `cores/`, shader assets, licenses and a quick start. Keep matching PDBs separately.
- [x] Resolve MSVC runtime dependencies for the app and every bundled DLL. Include SDL3.dll
      when dynamically linked. Test without Visual Studio, a developer PATH or a prior
      retroZ profile. Exclude test cores, personal settings, saves, games and BIOS files.
      [Clean runtime evidence](#clean-windows-10-runtime-check)
- [x] Give the executable an icon and version resources from CMake. Launch from Explorer
      without an extra console window. Preserve redirected CLI output, exit codes,
      `--version`, `--headless` and `--hash` for scripts.

**SW3.2** As a player, I want the features shown in the menus to work in the download.

- [x] Build the pinned OpenGL shader runtime as `librashader.dll`. Load a bundled preset,
      resize, switch presets and return to the unfiltered image. Verify fallback when the
      runtime is missing. [OpenGL shader tests](tests/shader_preset_gl.cpp) ·
      [Package fallback check](packaging/windows/smoke-test.py)
- [x] Apply the R3 video decision. If video ships, play a library clip from the unpacked ZIP
      and check pause and resume. Otherwise verify the still-image fallback and document it.
      [Tagged library evidence](#tagged-windows-zip-contents)

## W4 — Test and publish the ZIP

**SW4.1** As a maintainer, I want a broken Windows download to block publication.

- [x] Add a Windows job to [package.yml](.github/workflows/package.yml). Upload the ZIP and
      SHA-256 checksum on pull requests. In a separate job, download and unpack that artifact
      into a path containing spaces and non-ASCII text. Run outside the checkout with an
      isolated user profile. Assert each loaded core path points inside the extracted folder.
      [Workflow and extracted ZIP evidence](#windowed-ci-checks-and-normal-profile-upgrades)
      · [Hosted pull request package run](https://github.com/s4njee/retroZ/actions/runs/52511823920)
- [x] Adapt [the Linux smoke checks](packaging/linux/smoke-test.sh) to Windows. Generate the
      [test ROMs](tools/make-test-roms.py), run each applicable system for 120 frames, and
      check the selected DLL, frame count and exit status. Detect the melonDS error screen.
      Test Sega CD with its generated test BIOS and again with the BIOS missing.
- [x] Report passed, skipped and unavailable checks separately. Investigate the CTest working
      directory and Git discovery for `dolphin_lock`. Run windowed OpenGL, shader and W1
      checks on a graphics-capable Windows host. Retain test logs and failure screenshots.
      [Local results](#windows-smoke-results-and-release-verification)
- [x] Require separate Windows 10 and 11 offline qualification records for the exact
      ZIP before tagged publication.
      [Qualification evidence](#clean-machine-qualification-records)
- [ ] On clean Windows 10 and 11 x64 systems, extract as a standard user, disconnect the
      network and play through W1. Record OS build, GPU, driver and ZIP hash. Require these
      results for a public preview and repeat on stable candidates.
      [Offline hosted ZIP checks](#offline-checks-of-the-hosted-windows-zip)
      · [Offline RC3 guest checks](#offline-rc3-checks-on-windows-10-and-11)
      · [Offline RC3 controller tests](#offline-rc3-controller-only-gameplay)
      · [Offline RC2 guest checks](#offline-rc2-checks-on-windows-10-and-11)
      · [Offline Windows 10 runtime evidence](#clean-windows-10-runtime-check)
      · [Offline Windows 11 guest evidence](#clean-windows-11-runtime-check)
- [ ] Make Publish depend on Windows package verification. Run automated checks on every
      `continuous` build. For preview and stable tags, record clean-machine results against
      the candidate hash before promotion. Attach the tested ZIP and checksum alongside
      the other platforms, verify the published checksum and link the Windows quick start
      from the main README.
      [Local continuous release gate](out/windows-release-routing/continuous-release-gate.log)

## W5 — Preserve player data across upgrades

**SW5.1** As a player, I want predictable save locations on my PC and a removable drive.

- [x] Keep `%APPDATA%\retroZ\retroZ` as the default. Implement the planned `portable.txt`
      marker beside the executable in [Platform.cpp](src/platform/Platform.cpp). Show the
      active data folder and provide an action to open it. Explain a read-only destination
      before play so the player can choose a writable folder. [Windows package smoke test](packaging/windows/smoke-test.py)
- [x] Move a portable install to another drive letter. Verify settings, library entries,
      relative paths, BIOS lookup, saves, states and shader overrides follow it.
      [Second-volume evidence](#cancellable-game-opening-and-second-volume-relocation)
- [x] Verify a windowed portable run leaves an idle default profile untouched. Test normal
      mode with a pre-existing profile.
      [Windowed and normal-profile evidence](#windowed-ci-checks-and-normal-profile-upgrades)
- [ ] Upgrade a copy of the previous release's data. Verify SRAM after a full restart, F2/F4
      state recovery with a compatible core and a clear message for incompatible states.
      Confirm a configured core folder still wins over user and bundled cores.
      The published continuous release lists Linux and macOS assets. The Windows
      upgrade evidence uses earlier local candidate profiles. The RC3 smoke run loaded
      battery SRAM and automatic state from a copy of an RC2 profile and verified core
      search order. On the Radeon desktop, RC3 restored the exact manual 2048 board
      created by RC2 and preserved every file in the original profile. The offline guests
      verified manual state restart and the Windows 11 guest verified the message for
      a state made by a different core.
      The downloaded hosted development ZIP also reopened a copied RC3 Genesis
      battery save and automatic state on the Radeon desktop. It restored the exact
      manual 2048 board with F4 and preserved the original RC3 profile files.
      [RC2 to RC3 smoke receipt](out/windows-rc3/host-smoke/candidate.log)
      · [RC2 to RC3 manual state log](out/windows-rc3/host-2048-upgrade.log)
      · [RC3 restart and different-core results](#offline-rc3-checks-on-windows-10-and-11)
      · [RC3 to hosted ZIP save checks](out/windows-hosted/pull-request-artifact/Radeon-smoke/candidate.log)
      · [RC3 to hosted ZIP manual state log](out/windows-hosted/pull-request-artifact/Radeon-2048-upgrade.log)
      · [Manual state evidence](#keeping-manual-state-saves-and-loads-responsive)
      · [Published continuous assets](https://github.com/s4njee/retroZ/releases/expanded_assets/continuous)
- [x] Exercise interrupted writes, sharing violations, disk-full and two instances saving
      the same game. Check that the last complete file remains recoverable and the player
      sees any failed write. [Save-volume evidence](#release-promotion-and-full-save-volume-checks)
      · [Responsive battery-save recovery](#keeping-a-windows-session-responsive-during-battery-saves)
      · [Manual save state recovery](#keeping-manual-state-saves-and-loads-responsive)
      · [Automatic state recovery](#keeping-automatic-state-access-responsive)
      [R8](backlog.md#r8--no-lost-saves-no-silent-crashes)

## W6 — Make Windows devices and displays reliable

**SW6.1** As a player, I want a session to survive ordinary Windows desktop changes.

- [x] Open the same game by drag and drop, **Add folder**, the Classic loader and a quoted
      CLI path. Cover Unicode, long paths, a second drive, a disconnected share and an
      offline OneDrive file. An unavailable file should give a recovery action and leave
      the library responsive.
      [Native folder selection and share evidence](#library-scans-and-native-folder-selection)
      · [Disc and cancellation evidence](#cancelling-blocked-opens-and-checking-disc-tracks)
      · [Signed SMB recovery](#cancelling-a-live-windows-smb-open)
      · [Interactive startup recovery](#starting-retroz-with-a-rom-on-a-stalled-share)
      · [Classic loader recovery](#browsing-folders-in-the-windows-classic-loader)
      · [Windows Cloud Files recovery](#opening-games-from-windows-cloud-files-placeholders)
- [ ] Move between displays at 100%, 150% and 200% scaling. Check sharp pixels, menu hit
      targets, DS touch coordinates, Alt+Enter, Alt+Tab and restoration after unplugging
      a monitor. Verify the Windows reduced-motion preference in the library.
      [Mixed-DPI moves and virtual monitor removal](#moving-between-windows-displays-with-different-scaling)
      · [Local viewport and focus evidence](#windows-touchscreen-and-fullscreen-regression)
      · [Window recovery regression](#restoring-the-windows-window-inside-the-desktop)
      · [Reduced-motion evidence](#windows-reduced-motion-in-the-library)
      · [VSync retry evidence](#retrying-vsync-after-returning-to-the-window)
- [ ] Test Xbox, DualSense and 8BitDo controllers over USB and Bluetooth where supported.
      Reconnect during play and check player order, bindings, rumble and stuck inputs.
      Complete W1 with the controller alone.
      [Windows controller evidence](#xbox-controller-input-through-windows)
- [ ] Change the default audio output, unplug headphones and suspend/resume the PC. Verify
      sound returns, game speed recovers and background pause follows the user's setting.
      [Audio and wake recovery evidence](#windows-audio-and-wake-recovery)
      · [Live Windows endpoint switching](#wasapi-output-switching-on-windows)
      · [Windows S3 sleep and focus recovery](#resuming-a-session-from-windows-s3-sleep)

## W7 — Qualify and support a release

**SW7.1** As a player, I want to know what works and how to report a failure.

- [ ] Record the [R9 compatibility runs](backlog.md#r9--checked-on-real-machines-with-real-games)
      by Windows version, GPU, core revision and game. Cover Intel integrated graphics, AMD
      and NVIDIA, including 60 Hz, high refresh and variable refresh. Capture frame times,
      audio dropouts and memory use during a two-hour session.
      [AMD 60 Hz run](#windows-2048-gameplay-soak)
- [ ] Keep PlayStation and N64 in Preview until real games pass hardware rendering, input,
      saves and resume. Verify PS1 BIOS detection and disc changes, plus N64 analog input
      and rumble. Publish the results by system alongside known limitations.
      [N64 hardware rendering and diagnostic runs](#native-nintendo-64-rendering-on-radeon)
      · [PlayStation BIOS and disc tests](#native-playstation-disc-changes-on-radeon)
- [x] Distinguish a missing core, wrong architecture, missing dependency, missing BIOS and
      failed OpenGL setup. Include the attempted path and an actionable next step. Test a
      controlled crash, resolve its stack with the archived PDB and offer a local report
      the player can review before sharing. [Windows crash report test](tests/windows_crash_report.py)
- [x] Match the tag, Windows file properties, About box and `--version`. Check the
      extracted version before promoting the ZIP. [Version evidence](#tagged-windows-version-verification)
- [ ] Record the signing decision before the first stable tag. If enabled, sign on trusted
      release jobs before packing, verify signatures on extraction and checksum the final ZIP.
      [Signing evidence](#stable-windows-signing)
      · [Signing procedure](docs/packaging.md#qualify-and-publish-a-tagged-windows-candidate)
- [ ] Have a first-time player follow the download guide unaided. Confirm they can launch,
      play, save, update and resume. Record blockers in the release checklist and resolve
      open crash or data-loss reports before sign-off.

### Record for each release candidate

- Record the ZIP SHA-256, source commit, Windows edition and build, GPU and driver, display
  refresh and input device. Attach the CTest and package smoke logs.
- Check the checksum and extract to a new folder on each clean Windows test machine. Sign
  in as a standard user and run the game and save checks offline. Record separate results
  for the launcher, the first move, pause and resume, save and reload, and upgrade.
- Mark each advertised system with the exact core revision and the game tested. Record
  skipped hardware checks and link any issue that changes the supported systems list.

### Stable Windows signing

- The shipping branch records Authenticode signing for stable Windows tags. The
  Package workflow now signs both retroZ executables in the `windows-release`
  environment. It archives the signed files and computes the checksum used by the
  extracted-package tests and offline qualification. Promotion checks the signature
  result in the smoke receipt for that ZIP.
  [Recorded signing decision](https://github.com/s4njee/retroZ/commit/023c59124c70d6499b3ec359b3a66bd69bf15f2e)
  · [Packaging workflow](.github/workflows/package.yml)
- The installed Windows SDK rejected the HTTPS timestamp URL in the earlier signing
  script. SignTool timestamped both fixture executables with DigiCert's documented RFC
  3161 endpoint, then rejected the test certificate's untrusted root. The script removed
  the test key and produced no stable ZIP. The extracted-file verifier accepted valid
  timestamped signatures and rejected unsigned, modified, catalog-only and differently
  signed executable pairs. The promotion fixture required the signature result for a
  stable ZIP.
  [DigiCert timestamp endpoint](https://knowledge.digicert.com/general-information/rfc3161-compliant-time-stamp-authority-server)
  · [SignTool test](out/windows-signing/untrusted-signer.log)
  · [Extraction tests](out/windows-signing/signature-tests.log)
  · [Promotion tests](out/windows-signing/promotion-tests.log)
- The local `v0.1.0` build passed all 14 Release tests on rerun after an initial failure
  in the Blackbird timing test. The smoke test rejected the unsigned stable ZIP before
  opening either executable. The signing script also failed when the credentials were
  absent. The development and `0.1.0-rc.1` ZIPs passed the updated windowed smoke test,
  including all eleven generated game cases in each ZIP's supported core setup.
  [Release test rerun](out/windows-signing/stable-package-rerun.log)
  · [Unsigned archive check](out/windows-signing/unsigned-smoke.log)
  · [Credential check](out/windows-signing/missing-credentials.log)
  · [Development smoke](out/windows-signing/development-smoke.log)
  · [RC smoke](out/windows-signing/rc-smoke.log)
- A hosted signing run with the release certificate and the protected environment
  remains open.
- The Package workflow now routes a stable tag through the same protected signing job
  on a push and on manual dispatch. The local workflow check used the archive naming
  step and signing, smoke and publish conditions for seven event and ref combinations.
  A manually dispatched stable tag required signed output before smoke and skipped the
  release creation job. The local promotion suite also passed.
  [Workflow routing log](out/windows-release-routing/workflow-routing.log)
  · [Workflow lint](out/windows-release-routing/actionlint.log)
  · [Promotion tests](out/windows-release-routing/promotion.log)

## W8 — Installer, add-ons and new targets

- [ ] **SW8.1 · Installer.** Offer an optional installer with Start menu shortcuts and opt-in
      **Open with retroZ** registration. Test upgrades and uninstall while preserving player
      data and existing file associations. Continue publishing the ZIP.
      [Local setup and upgrade evidence](#windows-installer-qualification)
- [x] **SW8.2 · Add-ons.** Track Dolphin's Windows build and matching assets, a Windows PSP
      installation path, Cemu validation and Eden launch support in the [expansion backlog](expansion-backlog.md).
      Give each a documented install, boot and removal test before advertising support.
      [Windows Dolphin install, boot and removal evidence](#windows-dolphin-qualification)
      · [Windows PPSSPP install, boot and removal evidence](#windows-ppsspp-qualification)
      · [Windows Cemu install, boot and removal evidence](#windows-cemu-qualification)
      · [Windows Eden install, boot and removal evidence](#windows-eden-qualification)
- [ ] **SW8.3 · Graphics and ARM64.** Coordinate Windows Vulkan work with X13. Verify a
      hardware core can present frames and recover after resizing. Evaluate native ARM64
      separately once matching cores and a Windows test machine are available.
      [Windows Vulkan qualification](#windows-vulkan-qualification)

### Windows Vulkan qualification

- Windows x64 can present Vulkan core frames on a matching Direct3D 11 and OpenGL
  adapter. retroZ probes Win32 texture sharing before offering Dolphin's Vulkan
  renderer. OpenGL stays the Windows default. The bridge copies entirely on the GPU.
  [Renderer setup](README-WINDOWS.md#gamecube-and-wii-with-dolphin)
  · [Frame transfer and synchronization](docs/hw-render.md#windows)
- On Radeon RX 9070 XT, the graphics suite verified numbered frames, orientation,
  both libretro device interfaces and replacing the shared textures after changing
  picture resolution. The resize test changed the actual SDL window and verified
  fresh pixels in the same Vulkan context. With Mesa llvmpipe, the Vulkan-only
  test core was rejected cleanly and both Dolphin fixtures ran with OpenGL from the ZIP.
  [Native graphics tests](out/windows-vulkan/video-gl-native.log)
  · [Software fallback](out/windows-vulkan/video-gl-mesa.log)
  · [Dolphin on software OpenGL](out/windows-vulkan/packaged-dolphin-mesa)
- Pinned Dolphin 2609b ran the GameCube and Wii fixtures for 300 Vulkan frames
  each. A separate GameCube run changed the client from 533×400 to 1035×722,
  completed 900 frames and shut down normally.
  [Packaged GameCube boot](out/windows-vulkan/packaged-dolphin/gamecube.log)
  · [Packaged Wii boot](out/windows-vulkan/packaged-dolphin/wii.log)
  · [Native resize](out/windows-vulkan/dolphin-resize.log)
- Windows Vulkan verification on Intel and NVIDIA and commercial-game performance
  remain open.

### Windows ARM64 evaluation

- The `windows-arm64-release` preset built the frontend, launcher, test cores and
  test executables with the Visual Studio 2022 ARM64 cross tools and Windows SDK
  10.0.26100. The preset rejected an x64 compiler. The new crash reporter code
  linked the ARM64 unwind APIs and built the native crash test. The crash
  regression passed on x64.
  [Cross-build](out/windows-arm64/arm64-release.log)
  · [Compiler architecture check](out/windows-arm64/wrong-toolchain.log)
  · [PE audit](out/windows-arm64/pe-audit.log)
- Mesen compiled from its existing locked source with the locked LLVM-MinGW
  ARM64 target. Two builds produced the same SHA-256
  `fd9e57333ec3860192b2d8626a6b37e4a7f77ad7dee2b8746128a8dd24cfe9b5`.
  The current x64 frontend rejected that DLL with the architecture diagnostic.
  The pinned mGBA revision's MSVC build needs upstream portability work.
  [Locked ARM64 core install](out/windows-arm64/mesen-arm64-install.log)
  · [Mixed-architecture check](out/windows-arm64/x64-rejects-arm64/retroz.log)
  · [mGBA compiler trace](out/windows-arm64/mgba-arm64-msvc.log)
- The experimental `windows-11-arm` job compiled the native target. The hosted
  runner provided OpenGL 1.1, which prevented the windowed tests from running and
  blocked the subsequent Mesen probe. The headless probe now runs after a successful
  build even when the windowed tests fail. In the next run the core built and matched
  the lock, but the emulated compiler's `libLLVM-22.dll` was still locked after it
  exited. The installer now cleans up the compiler in a separate temporary directory
  and reports any compiler files it cannot remove on ARM64.
- With that fix, the hosted ARM64 frontend and Mesen ran the generated NES ROM
  for 120 frames. The frame hash `f6c810c95284865a` and audio hash `48567c026017a155`
  matched the local x64 run. The ARM64 runner still reported OpenGL 1.1 in the
  windowed checks. Desktop graphics, input and a release bundle still need ARM64
  qualification.
  [Local runtime limit](out/windows-arm64/native-runtime-gate.log)
  · [Hosted ARM64 build and graphics diagnostics](https://github.com/s4njee/retroZ/actions/runs/52511823913/job/162459388090)
  · [Hosted ARM64 core installation and compiler cleanup](https://github.com/s4njee/retroZ/actions/runs/52514331290/job/162467630009)
  · [Passing native ARM64 gameplay probe](https://github.com/s4njee/retroZ/actions/runs/52517002175/job/162476826144)
  · [Local x64 reference](out/windows-arm64/compiler-cleanup/windows-x86_64/retroz.log)
  · [CI](.github/workflows/ci.yml)
  · [Build and smoke test instructions](README-WINDOWS.md#evaluate-the-windows-arm64-build)

### Windows installer qualification

- The installer builder consumes the tagged Windows ZIP and checksum. It rejected
  a wrong checksum, a mismatched executable version, a development ZIP and a
  ZIP with portable player data. Setup installs for the current account, adds a
  Start menu shortcut and offers **Open with** for 15 cartridge extensions.
  [Builder and qualification instructions](docs/packaging.md#build-the-optional-windows-installer)
- Offline Windows 10 build 19044 and Windows 11 build 26100 standard accounts
  installed 0.1.0-rc.1 and upgraded to 0.1.0. Both installs matched all 77 files
  in their source ZIPs. Setup refused a directory containing a portable marker,
  and preserved the user's existing `.nes` default and alternative handler
  through opt-in, upgrade, opt-out and uninstall.
- On both guests, the Start menu shortcut opened the installed Library and
  Windows launched the exact Unicode 2048 cartridge through the registered
  handler with a separately installed Mesen core. The uninstall kept settings,
  SRAM and state fixtures, a user shader preset, the user-installed core and an
  untracked file in the install directory. It removed the launcher, Start menu
  shortcut, Installed Apps entry and retroZ's Open with entries.
  [Windows 10 trace](out/windows-installer/windows10-install-qualification.log)
  · [Windows 11 trace](out/windows-installer/windows11-install-qualification.log)
- The setup files are unsigned local test artifacts. Publication of the optional
  installer alongside the qualified ZIP remains open.

### Windows Dolphin qualification

- Built Dolphin 2609b at `ef51acdf9160f57da0222c2f9a705b685b5690a5` with the
  Microsoft-signed MSVC 19.53 x64 toolset, Windows SDK 10.0.26100 and Ninja.
  The source checkout matched all 25 dependency Git submodules and the pinned
  Sys tree. The DLL has SHA-256
  `fa932cf7f99efe6943a39a874b5ce0db93f832d912e942ee8d4d62cc29620f36`.
  The import audit identified only Windows-provided dependencies.
  [Source and assets](out/windows-dolphin/source-verification.log)
  · [Toolchain](out/windows-dolphin/toolchain.log)
  · [Build](out/windows-dolphin/build-msvc1953.log)
  · [DLL imports](out/windows-dolphin/dolphin-imports.log)
- The extracted Windows ZIP selected the installed DLL, mirrored Sys assets and
  booted original DOL and ELF fixtures from a Unicode path. Each completed
  300 frames and shut down on Radeon RX 9070 XT and Mesa 26.2.8 llvmpipe.
  The default user core directory passed the same native OpenGL smoke test.
  [GameCube](out/windows-dolphin/default-native/gamecube.log)
  · [Wii](out/windows-dolphin/default-native/wii.log)
  · [Software GL](out/windows-dolphin/mesa)
- The hosted Windows Dolphin job also ran the GameCube and Wii fixtures for 300
  frames each with Mesa llvmpipe and the matching Sys assets.
  [Hosted Dolphin tests](https://github.com/s4njee/retroZ/actions/runs/52514331290/job/162467630076)
- In an isolated installation, removal produced the Windows install command.
  Restoring the add-on restored playback and preserved a save, mirrored Sys
  assets and an unrelated file. The installer rejects an incomplete receipt
  and detects a DLL that changed after installation.
  [Removal and restore](out/windows-dolphin/lifecycle.log)
  · [Windows setup](README-WINDOWS.md#gamecube-and-wii-with-dolphin)
- Hosted CI verification and commercial games remain open. The fork's shared
  shader compiler contexts support EGL and GLX. On Windows the core logged
  shader worker initialization warnings during both successful probes.

### Windows PPSSPP qualification

- The source installer built the pinned PPSSPP commit `fa50bb197606` with Visual
  Studio 2022 x64 and installed matching assets under
  `%APPDATA%\retroZ\retroZ\cores`. The Windows build uses the pinned bundled zlib
  so toolchain-provided headers cannot take precedence over its libpng. The DLL
  import audit identified x64 machine type and the Windows and MSVC runtimes.
  [Build log](out/windows-ppsspp/build-bundled-zlib.log)
  · [DLL import audit](out/windows-ppsspp/ppsspp-imports.log)
- The extracted development ZIP opened a generated PSP homebrew ELF from a
  Unicode path on Windows 11. PPSSPP booted the guest, ran for 120 frames through
  native OpenGL, copied the matching compatibility data and kept an existing
  CWCheat file. The same smoke test passed against the default user installation.
  [Native boot trace](out/windows-ppsspp/native-boot.log)
  · [Default installation smoke](out/windows-ppsspp/default-user-smoke.log)
- Moving the DLL, stamp and assets out of the test core folder produced the
  Windows-specific install instructions. Restoring the three entries restored
  playback while keeping the PSP save fixture and mirrored assets intact.
  Commercial PSP games still need a local ROM library.
  [Removal and restore test](out/windows-ppsspp/lifecycle.log)
  · [Install, smoke test and removal instructions](docs/ppsspp.md)

### Windows Cemu qualification

- The Windows x64 Libretro nightly reported Cemu `2.6-411-gb487cb70` and installed with DLL
  SHA-256 `bfacce43c94f52567b38cd5f9a62f94c211822cb8ef81efd776af1464908aefa`.
  The import audit confirmed x64 and Windows-provided dependencies. The same DLL
  and receipt were installed in the default user core folder.
  [Install log](out/windows-cemu/install.log)
  · [Default user installation](out/windows-cemu/default-install.log)
  · [Import audit](out/windows-cemu/imports.log)
- The packaged frontend ran an original Wii U RPX from a Unicode folder for
  180 frames using OpenGL 4.5 on the Radeon RX 9070 XT. RetroZ screenshots
  captured both colors from the GX2 probe before and after resizing the client
  from 800×600 to 1028×704. The content shut down cleanly.
  [Native startup trace](out/windows-cemu/installed-boot.log)
  · [Resize and frame capture trace](out/windows-cemu/current-snapshot-proof.log)
  · [Reproduce with the Wii U fixture](docs/packaging.md#cemu-wii-u)
- Removing the DLL and receipt gave the Windows install command when opening the
  probe. Restoring the pair restored playback and preserved the save fixture,
  user configuration and installed graphics-pack data. Commercial Wii U games
  and Windows Vulkan remain open.
  [Removal and restore test](out/windows-cemu/lifecycle.log)
- An update with a locked receipt reproduced an installer inconsistency. The
  DLL was replaced while the old receipt stayed in place. The installer now
  serializes updates and keeps the previous DLL and receipt when Windows
  denies file replacement.
  [Reproduced update failure](out/windows-cemu/locked-receipt-baseline-result.log)
  · [Sharing violation regression](tests/windows_cemu_install.py)

### Windows Eden qualification

- The optional installer verified the official v0.2.1 Windows x64 ZIP
  with SHA-256 `ff498e5da9630216926ac3cbe9fb493b14930665c728a40a8f5b59507fdd7ebf`
  and installed it under `%LOCALAPPDATA%\Programs\Eden`. The offline archive
  test rejected a wrong checksum. Repeating setup kept a portable data fixture
  intact, and an unrelated destination was left in place.
  [Default install](out/windows-eden/default-user-install.log)
  · [Installer and offline setup](docs/eden.md#windows-install-and-smoke-test)
- The extracted ZIP launched the generated homebrew NRO on Windows 11 through
  a configured Unicode executable path and through default discovery. Eden
  printed the guest boot marker in both runs with its own Vulkan renderer.
  The Windows session test observed the libretro game pause while Eden was
  active, resume after it exited and keep its save and play history. Closing
  retroZ left the second test process running.
  [Configured path](out/windows-eden/package-configured/retroz.log)
  · [Default discovery](out/windows-eden/package-discovery/retroz.log)
  · [Guest boot log](out/windows-eden/package-discovery/eden.log)
  · [Session regression](out/windows-eden/targeted-tests.log)
- Moving the program folder produced the Windows install hint and kept the
  portable data fixture. A test copy of the restored installation booted again
  through the configured path. Commercial Switch games and a build of the pinned Eden source
  on Windows remain open.
  [Removal and restore trace](out/windows-eden/removal.log)
