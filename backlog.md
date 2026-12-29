# retroZ — Shipping Backlog

What is left before retroZ is a product: something a stranger can download for their computer,
open without a warning, play a game with in a few minutes, and keep using across updates
without losing a save. Everything here serves that. New systems and features are in
[expansion-backlog.md](expansion-backlog.md) and [docs/backlog.md](docs/backlog.md), and wait
until 1.0 is out unless an epic below pulls one in.

This file orders the work and adds what no plan has yet. Where a story already exists in
[plan.md](plan.md) (M7, M8, M9) or another backlog, it is named here and not repeated. IDs,
personas, sizing and the Definition of Done follow [plan.md §4](plan.md#4-conventions), with
`R<n>` for epics and `SR<n>.<m>` for stories.

*Written 2026-12-27 against `shader-presets` at `4e5790d`.*

## Where it stands

| | Linux x86_64 | macOS, Apple Silicon | Windows |
| --- | --- | --- | --- |
| Download | AppImage | `.zip` with `retroZ.app` | None: build from source |
| Cores inside | 9, pinned by SHA-256 | 9 from the latest nightly builds | — |
| Opens without a warning | Yes | No: not notarized | — |
| Checked in CI | Built, tested, run on five distributions | Built, tested, run from the `.zip` | Built and unit-tested |

- The [`continuous` prerelease](https://github.com/s4njee/retroZ/releases/tag/continuous) was
  refreshed from `main` at `7749816` with an AppImage and a macOS zip. The version is 0.1.0.
- GameCube, Wii, PSP, Wii U and Switch need an installer script from a source checkout, so
  someone who only downloads retroZ can't play them.
- PlayStation and Nintendo 64 are bundled but not yet verified with real games (M7).
- The library, the Sega systems and `.7z` support are on `main`.

## Decisions to make first

These are the owner's, they cost money or set policy, and several epics wait on them.

| Decision | Needed by | Notes |
| --- | --- | --- |
| Pay for an Apple Developer account (US$99 a year)? | R5 | Without it every Mac user has to go through System Settings to open the app. |
| Pay for Windows code signing? | R4 | Without it SmartScreen warns on every download until the file earns a reputation. |
| May downloads contain an H.264 decoder? | R3 | The library's videos need one. Using the decoders macOS and Windows already have avoids the question there. |
| Bundle the non-commercial cores (Snes9x, Genesis Plus GX, PicoDrive)? | R3 | A package with them can't be sold or put in a commercial bundle, and some channels won't take it. |
| Which systems does 1.0 promise? | R2 | A proposal is in SR2.2. |
| Intel Macs: supported, or build from source? | R5 | CI already builds the program for both; the cores are the work. |

## Order

| Epic | What | Size | Order | Needs |
| --- | --- | --- | --- | --- |
| [R1](#r1--a-main-branch-that-can-be-released) | A `main` branch that can be released | S | 1 | — |
| [R2](#r2--decide-what-10-is) | Decide what 1.0 is | S | 2 | — |
| [R3](#r3--cleared-to-distribute) | Cleared to distribute | M | 3 | R2 |
| [R4](#r4--windows-download) | Windows download | M | 4 | R1 |
| [R5](#r5--macos-signed-notarized-pinned) | macOS: signed, notarized, pinned | M | 4 | R1, the Apple account |
| [R6](#r6--linux-finishing) | Linux finishing | S | 5 | R1 |
| [R7](#r7--the-first-five-minutes) | The first five minutes | M | 6 | R2 |
| [R8](#r8--no-lost-saves-no-silent-crashes) | No lost saves, no silent crashes | M | 6 | — |
| [R9](#r9--checked-on-real-machines-with-real-games) | Checked on real machines with real games | M | 7 | R4, R5 |
| [R10](#r10--the-release-process) | The release process | S | 5, with the first tag | R1 |
| [R11](#r11--updates-and-privacy) | Updates and privacy | S | 8 | R10 |
| [R12](#r12--documentation-website-and-support) | Documentation, website and support | M | 8 | R2 |

R4, R5 and R6 don't depend on each other. A first tagged release (0.2.0) should go out as soon
as R1, R3 and R10 allow, to exercise the pipeline long before 1.0.

---

## R1 — A `main` branch that can be released

Publishing happens from `main` and from version tags.

**SR1.1** As a packager, I want everything that is finished to be on `main`.
- [x] The uncommitted work is committed in pieces that each build and pass on their own: the
      library (X16), the Sega systems (X3), `.7z` archives (SX2.2) and the video player. Work
      that isn't ready is parked on its own branch, not left in the working tree.
      See `00955cc`, `055e40b`, `eb6cd78` and `abcdf0b`. Parked changes are on
      `parked/shipping-preflight`.
- [x] [Pull request 1](https://github.com/s4njee/retroZ/pull/1) is merged at `7749816`.
      [CI](https://github.com/s4njee/retroZ/actions/runs/52226230415) and
      [Package](https://github.com/s4njee/retroZ/actions/runs/52226230464) passed on `main`.
- [x] The `continuous` tag points at `7749816`. Both published downloads matched their SHA-256
      checksums. The extracted macOS app passed signature verification and its smoke tests.

**SR1.2** As a developer, I want a red check to mean something is broken.
- [x] `library_session` waits for the library to draw each screen before sending its keys.
      It passed three local macOS runs, five Linux runs under CPU load, and the shipping workflows.
- [x] The video timing test waits for the next frame to be buffered before checking its clock.
      The N64 search test checks the whole 8 MB range and reports elapsed time. Both tests
      passed 50 times on macOS under CPU load. The full macOS suite passed all 19 tests.
- [x] [`main` requires pull requests and passing CI and Package checks](https://github.com/s4njee/retroZ/settings/branches).
      GitHub enforces the 15 checks from its Actions app, even for admins, and requires the
      branch to be current with `main`. The required jobs are those in the current `main`
      workflows. Review the rules when adding or renaming release gates.
- [x] Ship changes through short-lived branches with a few commits each. SR1.2 starts this
      practice on `shipping/r1-ci`.

## R2 — Decide what 1.0 is

retroZ opens to the library, offers Classic menus and starts a game directly when its file is
opened. The release tiers describe what players can expect on each download.

**SR2.1** As a developer, I want one description of the product that every document shares.
- [x] plan.md §1 is rewritten for what retroZ is now: the library is what it opens with
      (decided 2026-12-27, [library plan](docs/library-plan.md) §8), the ZSNES GUI is its
      Classic menus, and opening a file directly is still instant.
- [x] The "no library" lines in plan.md §1.1 and §1.2 and the row under *Not planned* in the
      expansion backlog go, as the library plan lists.
- [x] M9 keeps the existing Classic-menu golden tests. The full side-by-side audit follows 1.0.
- [x] [plan.md §1.2](plan.md#12-non-goals-for-v10) excludes netplay, movies, additional systems,
      run-ahead and RetroAchievements from the 1.0 release criteria.

**SR2.2** As a player, I want to know which systems I can count on.
- [x] The README, Classic core list, disc chooser and library show release tiers. Systems with
      integrated cores are Preview while release distribution and R9 checks are outstanding.
- [ ] Owner confirms the proposed Supported set for 1.0. Promote systems as they meet the
      distribution and real-game requirements:

  | Tier | Meaning | Systems |
  | --- | --- | --- |
  | Supported | Core bundled on every OS, tested in CI, real games checked (R9) | NES, SNES, Game Boy and Color, GBA, DS, Genesis, Master System, Game Gear, Sega CD, 32X |
  | Preview | Integrated, distribution or real-game checks pending | Includes PlayStation and Nintendo 64 until M7's verification is done |
  | Add-on | A separate installation | GameCube, Wii, PSP, Wii U, Switch, PlayStation 2 and Nintendo 3DS |

- [x] GameCube, Wii, PSP and Wii U use the source-checkout installers for 1.0. Switch,
      PlayStation 2 and Nintendo 3DS can use separately installed emulators. CONFIG → CORES
      remains available for the cores in the package's signed catalog.

## R3 — Cleared to distribute

Nothing here is code-heavy, and all of it can block a release late. plan.md §8 has asked for
a licensing review "before the first public release" since the start.

**SR3.1** As a packager, I want to know the bundle's licenses are compatible.
- [x] [plan.md §8](plan.md#8-licensing) records the current core-free policy for tagged downloads.
      The buildbot offers separate downloads. A release that combines the GPL-2.0-only frontend
      with GPL-3.0-only cores needs a compatibility review.
- [x] Tagged packages omit Snes9x, Genesis Plus GX and PicoDrive. The README records the
      non-commercial terms for development downloads that bundle them.
- [ ] The owner confirms the licensing policy for publishing development bundles and the
      core distribution plan for 1.0.

**SR3.2** As a packager, I want to be able to give anyone the source of every binary I ship.
- [x] The ARM64 Linux source builds record commit-pinned source archives and license files.
- [ ] Reconcile the original binary-to-source revisions for the stable buildbot archives
      and Apple Silicon nightlies before bundling their binaries in a tagged release.
- [x] AppImage, macOS and Windows staging records the exact SDL3 checkout and sources and
      licenses for optional runtimes. Local packages with FFmpeg include its build recipe.
- [x] The AppImage, macOS app and Windows ZIP builds fail on missing source or license records
      for their included core binaries, SDL3 and optional runtimes, or on an unexpected library.

**SR3.3** As a player, I want videos in the library without retroZ shipping a patented codec.
- [x] Tagged downloads use still images. The library and packaging notes describe the optional
      `retroz-video` library for local builds and the pending decision on shipping a decoder.

**SR3.4** As a packager, I want every asset's origin on file.
- [x] Xcalibur Inter's name, source revision and OFL terms are recorded in
      [asset provenance](assets/xxplorer/PROVENANCE.md), along with the original console glyphs.
- [ ] Confirm redistribution permission for the copied xxplorer tokens and design-system icons.
- [x] The README screenshots use generated fixtures, including `loop.sfc` running through
      Snes9x. Reuse these sources when building the R12 website.
- [x] Public web and GitHub searches found a similarly named [Z80 hardware project](https://boardrepo.com/formix/retroz)
      and a [productivity app](https://github.com/native-productions/retroz), with no matching
      emulator or emulator frontend in the reviewed results.
- [x] The package audits reject game images, BIOS folders and archived games. The generated ROMs
      run in smoke tests from outside the staged payload.

## R4 — Windows download

Package builds a portable ZIP and a per-user installer. The Windows release gates need a
hosted package run and clean consumer Windows machines.

**SR4.1** As a player on Windows, I want to download retroZ and play.
- [x] The development ZIP stages `retroz.exe`, pinned cores and licenses. Its `portable.txt`
      marker keeps app data beside the executable. Tagged packages follow SR3.1.
- [x] `cores.lock.json` pins the `windows-x86_64` buildbot archive and core binaries.
- [x] Package runs the new Windows job for PRs and tags. The job tests the unpacked ZIP and
      the installer, checks dependencies and generates checksums. Publish waits for the job.
- [ ] Run the new hosted Windows package job and verify the packaged app and shader runtime.
      The package selects static MSVC CRT linkage and the smoke test checks the import table.
- [ ] Run the complete package on clean Windows 10 and 11 machines without Visual Studio.
- [x] The tagged package uses still images under the [SR3.3 policy](docs/library-plan.md#8-open-questions).

**SR4.2** As a player on Windows, I want no security warning.
- [x] The per-user NSIS installer registers game formats under **Open with**. It includes an
      uninstaller that removes its own files and registrations. The portable ZIP remains available.
- [ ] Verify signing of the executable, installer and uninstaller with the owner-provided
      Windows signing credentials. The signing script uses a temporary PFX and removes it after use.

## R5 — macOS: signed, notarized, pinned

The `.zip` from `packaging/macos/package.sh` works, with three gaps.

**SR5.1** As a player on macOS, I want the app to open when I double-click it.
- [ ] plan.md's S8.3.1: Developer ID signature with hardened runtime, notarized and stapled,
      document types for game files, shipped as a `.dmg`.
- [ ] Signing and notarizing run in `package.yml` from secrets, on tags and on `main` only, so
      pull requests from forks never see them.
- [ ] Entitlements are decided and tested: `allow-jit` for the dynarecs, and
      `disable-library-validation`, which cores the player adds (and Dolphin, PPSSPP and Cemu)
      need. This settles plan.md's open question 3.
- [ ] The smoke test runs the signed app, and one dynarec core (Nintendo 64 or DS) for real:
      the hardened runtime is what plan.md's risk table expects to break them.

**SR5.2** As a packager, I want two builds of the same tag to hold the same cores.
- [ ] macOS cores are pinned: built from pinned commits in CI (S8.1.2), or copied once to a
      release of this project with their hashes in `cores.lock.json`.
- [ ] The Sega cores are in the macOS app and the AppImage alike once X3 is committed.

**SR5.3** As a player with an Intel Mac, I want to know where I stand.
- [ ] By the decision above: a universal app with x86_64 cores, tested on an Intel Mac or under
      Rosetta, or "Apple Silicon only" stated on the download page.

## R6 — Linux finishing

The AppImage is the most finished package. ARM Linux, Flatpak and the Steam Deck are X8 in the
expansion backlog and come after 1.0.

**SR6.1** As a player on Linux, I want the AppImage to behave like an installed program.
- [ ] AppStream metadata in the image, validated in CI with the desktop file.
- [ ] Update information embedded, so AppImage update tools can fetch only what changed.
- [ ] A DS game on a system without `libOpenGL.so.0` gets a message naming the package to
      install. Today the hint is only in the log and the docs.
- [ ] Checked by hand under Wayland and X11, with fractional scaling, on GNOME and KDE.

## R7 — The first five minutes

The Player persona "wants to double-click a ROM and play". Nobody outside the project has
tried.

**SR7.1** As a new player, I want to get from the download to a running game without help.
- [ ] With an empty data folder, retroZ opens to one clear action: choose the folder your games
      are in. Opening a game file directly still skips all of it.
- [ ] A game that needs a BIOS says which file is missing and has a button that opens the
      folder it goes in.
- [ ] A game for an add-on system (SR2.2) says how to get that system, not "no core found".
- [ ] Common gamepads (Xbox, DualSense, Switch Pro, 8BitDo) work in the library and in games
      without binding anything. Controller-only play (Q5 in docs/backlog.md) is done for the
      library.
- [ ] Double-clicking a game file in the file manager opens it in retroZ on all three OSes.
- [ ] The library looks finished without scraped media. Getting pictures and videos needs the
      player's own Skyscraper and ScreenScraper account; the app says so in one place and links
      to a guide.

**SR7.2** As the owner, I want to watch people fail before the release does.
- [ ] Three people who have never seen retroZ each install it and start a game on their own
      computer, one per OS, unaided. Every place they stop is written down and fixed or made
      a story.
- [ ] Every message a player can see is read through once for developer wording.

## R8 — No lost saves, no silent crashes

**SR8.1** As a player, I want my saves to survive anything retroZ does.
- [ ] plan.md's S9.2.1: an hour of fuzzing without a crash, damaged savestates and battery
      saves rejected with a message, battery saves flushed regularly.
- [ ] Save safety (Q3 in docs/backlog.md): undo for states, three kept versions of each
      battery save. Pulled into 1.0.
- [ ] A test kills retroZ while it writes a save, a state and the settings; each file is the old
      or the new version, never half of one.
- [ ] A full disk or a read-only data folder gives a message, and the game goes on.
- [ ] A game in iCloud Drive or OneDrive that hasn't been downloaded gives a message that says
      so.

**SR8.2** As a player, I want a new version to open what the old one saved.
- [ ] `retroz.cfg`, savestates and the library's store carry a format version. A newer retroZ
      reads older ones; an older retroZ refuses a newer state with a message.
- [ ] CI keeps a data folder written by each tagged release and opens it with the current build.

**SR8.3** As a player, I want a crash to leave something I can send.
- [ ] When retroZ or a core crashes, a report is written beside the log: version, OS, core and
      its version, and a stack trace. Symbols for each release are kept so the trace can be
      read.
- [ ] The next start says that it crashed and offers to open the folder. Nothing is uploaded.
- [ ] Unplugging the controller or the sound device, closing the lid and changing displays
      during a game each leave it running or paused, never crashed.
- [ ] A two-hour session of one game shows no growth in memory.

## R9 — Checked on real machines with real games

Nearly all testing so far is generated test ROMs, in CI and on one M1 Mac.

**SR9.1** As a player, I want the systems called Supported to be so.
- [ ] M7's verification of PlayStation and Nintendo 64 with their real cores, which moves them
      from Preview to Supported.
- [ ] `docs/compatibility.md`: for each Supported system on each OS, at least five well-known
      games checked for boot, 30 minutes of play, a battery save, a state and a cheat, with
      the date and version.
- [ ] Wii U and the other add-ons get the same once they have a real game to run
      ([expansion backlog](expansion-backlog.md#wii-u-what-is-left)).

**SR9.2** As a player, I want full speed on an ordinary computer.
- [ ] `docs/perf.md` names three reference machines (an M1 Mac, a Windows laptop with
      integrated graphics, a Steam Deck) and records frame times for one demanding game per
      Supported system.
- [ ] Every Supported system holds full speed on all three, or the page says what doesn't.
- [ ] The stutter reported in *Pokémon HeartGold* on the M1 is found and fixed or explained.
- [ ] Checked on Intel, AMD and NVIDIA graphics on Windows, and on a 120 Hz and a
      variable-refresh display.

**SR9.3** As the owner, I want release candidates to find what I can't.
- [ ] `v1.0.0-rc.N` builds go to a handful of outside testers.
- [ ] 1.0 is tagged when two weeks pass with no open crash or lost-save report.

## R10 — The release process

`package.yml` already turns a `vX.Y.Z` tag into a release with the AppImage and the macOS
`.zip`. The rest of S8.5.1, and what surrounds it, is missing.

**SR10.1** As a packager, I want a release to be one tag.
- [ ] One version number, in `CMakeLists.txt`, reaches `--version`, the app's About window,
      `Info.plist`, the Windows file properties and every file name. The tag must match it or
      the workflow stops.
- [ ] `CHANGELOG.md`, written for players, with a section per release. Release notes come from
      it, not from commit titles.
- [ ] Every artifact has a checksum and a build attestation, so a download can be traced to
      the workflow run that made it.
- [ ] Tags with `-rc.N` publish as prereleases. `continuous` stays as it is.
- [ ] `docs/release-checklist.md`, which plan.md §7 names and nobody has written: the manual
      checks per OS before a tag.
- [ ] 0.2.0 is released this way as a rehearsal.

**SR10.2** As a developer, I want to know when a dependency needs updating.
- [ ] Pinned things (cores, SDL3, librashader, FFmpeg, Dolphin, the Actions used by the
      workflows) are listed in one place with their versions, and checked on a schedule.

## R11 — Updates and privacy

**SR11.1** As a player, I want to hear about a new version.
- [ ] retroZ can check for a newer release and show a notice that links to the download page.
      It doesn't install anything in 1.0.
- [ ] It needs the HTTPS client from SX7.1 in the expansion backlog, pulled forward, or the
      check is left to the AppImage's update information and a link on Windows and macOS.
- [ ] The player is asked before the first check, and can turn it off.

**SR11.2** As a player, I want to know what retroZ sends anywhere.
- [ ] A short privacy page: retroZ has no telemetry and no accounts; the update check fetches
      one public file; scraping is done by Skyscraper under the player's own account.
- [ ] A test fails if retroZ opens a network connection the page doesn't list.

## R12 — Documentation, website and support

The README is about 650 lines written for people who build retroZ, and parts are out of date: its
status paragraph says the Windows and macOS packages are next.

**SR12.1** As a player, I want to find out what this is and get it in one screen.
- [ ] The README opens with what retroZ is, a screenshot and the three downloads. Building,
      architecture and testing move to `docs/`. Status and roadmap match reality.
- [ ] A user guide (plan.md's S9.3.1): installing, BIOS files, controls, the library and
      getting media for it, and a troubleshooting page that starts with where the log is.
- [ ] A one-page website with a download button for the visitor's OS and a short FAQ: where
      games come from, why macOS or Windows may warn, which systems work.

**SR12.2** As a player with a problem, I want to know where to take it.
- [ ] Issue forms that ask for the version, OS, core, the log and the crash report.
- [ ] A known-issues page, linked from the release notes.
- [ ] `SECURITY.md`: how to report a file that crashes retroZ, and what is fuzzed.

**SR12.3** As a contributor, I want to know how to help.
- [ ] plan.md's S9.3.2: `CONTRIBUTING.md` with the golden-image workflow, and
      `docs/architecture.md`, which the plan names and doesn't exist.

---

## After 1.0

| What | Where |
| --- | --- |
| Flathub, AUR, Homebrew and winget | [X15](expansion-backlog.md#x15--distribution-channels) |
| ARM Linux, Flatpak and the Steam Deck | [X8](expansion-backlog.md#x8--arm-linux-flatpak-and-steam-deck) |
| Installing and updating cores from inside retroZ, unless SR2.2 pulls it in | [X7](expansion-backlog.md#x7--network-foundation-and-core-downloads) |
| More systems, movies, netplay, Vulkan | [expansion-backlog.md](expansion-backlog.md) |
| Per-game settings, run-ahead, RetroAchievements | [docs/backlog.md](docs/backlog.md) |

## Not needed to ship

| Idea | Why not for 1.0 |
| --- | --- |
| Updates that install themselves | A notice and a link are enough at this size, and an updater is one more thing to sign and secure. |
| The Mac App Store and Microsoft Store | Their rules for programs that load other code need study, and direct downloads reach the same people. |
| Windows on ARM | No pinned cores for it. |
| Telemetry or crash uploads | Not planned at all. Crash reports stay on the player's computer (SR8.3). |
| Translations | See the expansion backlog's *Not planned*. Worth another look now that the library draws real fonts. |
