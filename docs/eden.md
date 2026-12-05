# Eden maintenance and verification

retroZ launches a separately installed Eden on Linux and Apple Silicon macOS. Keep the source pin in the top-level
`eden` gitlink. The installer always checks out that pin. It does not follow branch updates
on its own, bundle an Eden binary, or touch the user's Eden data.

## Move the pin

Start with a clean Eden submodule. `git submodule status -- eden` shows the current commit.
Fetch the desired upstream commit and keep its identity in the parent repo by staging the
gitlink. For the current upstream `master` head:

```bash
python3 tools/install-eden.py --fetch-only
git -C eden fetch --depth=1 origin master
git -C eden checkout --detach FETCH_HEAD
git add -- eden
git diff --cached --submodule=short -- eden
```

Install and verify before committing the parent change. The installer reads the staged gitlink
when testing a pin update. An alternate prefix keeps the test binary separate from a daily
install:

```bash
prefix="$PWD/build/eden test install"
python3 tools/install-eden.py --install-to "$prefix" --jobs 8
python3 packaging/eden-smoke-test.py build/linux-debug/retroz "$prefix/bin/eden"
python3 packaging/eden-smoke-test.py out/retroZ-x86_64.AppImage "$prefix/bin/eden"
```

Use the regular [Linux packaging workflow](packaging.md) to make the AppImage. The smoke test
uses an isolated profile and a generated homebrew NRO with no third-party code or data. It
checks that the guest ran by looking for a string the program prints in Eden's log. The test
uses OpenGL on Linux so it works in Xvfb without Vulkan presentation support. On macOS it uses
MoltenVK in a desktop session. If Eden asks for decryption keys on its first start, choose
**No** for this homebrew test. The test cleans up only its own processes and data.

### macOS build and smoke test

Use an Apple Silicon Mac with the Xcode command-line tools and the [Eden build dependencies](https://git.eden-emu.dev/eden-emu/eden/src/branch/master/docs/Deps.md).
The installer uses Homebrew Clang and its module scanner, the Xcode SDK, and the Homebrew Qt
base and Charts formulas. For example:

```bash
brew install cmake ninja llvm lld qtcharts ffmpeg sdl3 libusb glslang vulkan-loader
python3 tools/install-eden.py --jobs 8
python3 packaging/eden-smoke-test.py ~/Applications/retroZ.app ~/Applications/eden.app --discover
```

The macOS install keeps Eden's bundle layout and uses the installed Homebrew runtime libraries.
Use `--install-to DIR` to put a test copy of `eden.app` somewhere other than `~/Applications`.
For a test copy, pass its path to the smoke test and omit `--discover`.

To abandon an uncommitted pin change, restore only the `eden` entry to the parent's committed
revision and fetch it again. To roll back a committed change, restore the gitlink from a known
good retroZ revision, test it and commit that rollback as its own change.

```bash
git restore --source=HEAD --staged -- eden
python3 tools/install-eden.py --fetch-only
```

## Manual checks

- On X11, Wayland, and macOS, launch an `.nro` from LOAD GAME, the recent list, drag and drop,
  and the command line. Try a path with spaces and Unicode. Repeat with the packaged frontend.
- With a libretro game loaded, launch Eden. Try retroZ's gameplay keys and controller shortcuts
  while Eden is active. Close Eden and confirm the original game is paused and can resume.
- Check the missing executable message in a clean profile and again with a bad `[paths] eden`
  value. Close retroZ while Eden is open and verify Eden stays open.
- With your own console files and a supported game dump, verify boot, a controller and a save in
  Eden. Configure or import those files in Eden. Do not put the game's data, keys or firmware in
  retroZ's fixtures, profiles or packages.
