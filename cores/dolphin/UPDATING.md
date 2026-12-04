# Updating Dolphin

retroZ builds GameCube and Wii support from Dolphin's source. That source is a git submodule
here, `cores/dolphin/source`, pinned to a Dolphin release tag. These are the instructions for
moving it to another tag, newer or older. The plan behind them is in
[docs/dolphin-plan.md](../../docs/dolphin-plan.md) (section 4).

## What is pinned

- **The submodule** is [libretro/dolphin](https://github.com/libretro/dolphin), the libretro
  team's fork of [Dolphin](https://github.com/dolphin-emu/dolphin). Upstream Dolphin isn't a
  libretro core; the fork is, and it merges upstream's release tags.
- **Release tags** are `YYMM`, sometimes followed by a hotfix letter: `2609`, `2609a`, `2609b`.
- **"Dolphin 2609b"** means the newest of the fork's own commits that contains upstream's tag
  2609b and no newer release tag. That's the tag with every libretro fix made for it. The fork
  often merges a few tags in one pull request, so this can be a "Merge tag" commit on that
  request's branch.
- **`dolphin.lock.json`** records the tag, what the tag points to upstream, the submodule
  commit and where it comes from, the `Externals/` commits, and the `Data/Sys` tree.
- **`externals.txt`** lists the `Externals/` submodules the build needs. Only those are ever
  downloaded, shallow.
- **`options.cmake`** holds the build settings `tools/install-dolphin.py` passes to Dolphin's
  CMake: the libretro core, bundled libraries only, and what's turned off and why.

## Moving to a tag

```bash
python3 tools/update-dolphin.py --list         # release tags, and which the fork carries
python3 tools/update-dolphin.py 2609b          # move to Dolphin 2609b
```

The tool resolves the tag, moves the submodule (shallow) and its listed Externals, rewrites
`dolphin.lock.json` and stages the submodule. It then prints:

- the changelog link
- whether `Data/Sys` changed
- which Externals changed (check their licenses)
- a reminder that savestates don't carry over between Dolphin versions

Then:

1. **Get a clean checkout of what's pinned.** If you didn't run the tool yourself, for example
   to review someone else's update, run
   `git submodule update --init --depth 1 -- cores/dolphin/source`.
2. **Build, install and test the core:** `python3 tools/install-dolphin.py` (M12's E12.3),
   then the `dolphin` tests (E12.10).
3. **Commit** `cores/dolphin` and `.gitmodules` together, as "Dolphin: update to 2609b".
4. **Tell players:**
   - savestates from the previous version won't load
   - memory cards and Wii saves are unaffected

Going back to an older tag is the same command. Tags older than 2412 are refused unless you
pass `--allow-old`: retroZ hasn't checked them.

## A tag the fork doesn't carry yet

`--list` says "not merged by the fork" for these: a release the libretro team hasn't merged yet,
or a hotfix they skipped (2606a, for example).

1. **Merge it yourself.** Run `python3 tools/update-dolphin.py 2606a --merge`.
   - **What it does:** in a work clone it branches `retroz/2606a` from the newest fork commit
     that contains no newer tag, and merges the tag there.
   - **If it conflicts:** resolve the conflicts in the work clone and commit. They're nearly
     always in the files the fork patches (`Source/Core/Core/Core.cpp`, `BootManager.cpp`,
     CMake files), and the fork's earlier "Merge tag" commits show how each was resolved
     before.
2. **Build and test it** from the work clone.
3. **Push it.** This needs a fork of `libretro/dolphin` that retroZ can push to. It's created on
   GitHub the first time this is needed, not before. Then run:

   ```bash
   python3 tools/update-dolphin.py 2606a --merge --work <work clone> --push <fork URL>
   ```

   This pushes `retroz/2606a`, points the submodule at the fork (`.gitmodules`) and pins the
   merge.
4. **Offer it upstream.** Open a pull request with the branch against `libretro/dolphin`. Once
   the fork carries the tag itself, the next ordinary update points the submodule back at
   `libretro/dolphin`.

## Without the tool

The same steps by hand, for checking the tool or when it can't run:

```bash
# 1. What the tag points to upstream (the ^{} line is the commit)
git ls-remote https://github.com/dolphin-emu/dolphin refs/tags/2609b 'refs/tags/2609b^{}'

# 2. The fork's commits that contain it, newest first, in a commits-only clone
git clone --filter=tree:0 --no-checkout --single-branch https://github.com/libretro/dolphin /tmp/dolphin-history
cd /tmp/dolphin-history
git fetch --no-tags --filter=tree:0 https://github.com/dolphin-emu/dolphin '+refs/tags/*:refs/tags/*' '+refs/heads/master:refs/remotes/upstream/master'
git rev-list --topo-order --ancestry-path <tag commit>..master --not upstream/master | head
#    Pick the newest one for which no newer release tag is an ancestor:
git merge-base --is-ancestor <newer tag> <commit> || echo "doesn't contain it"

# 3. Move the submodule and its Externals
cd -
git -C cores/dolphin/source fetch --depth 1 origin <commit>
git -C cores/dolphin/source checkout --detach <commit>
grep -v '^#' cores/dolphin/externals.txt | xargs -r git -C cores/dolphin/source submodule update --init --depth 1 --
git add cores/dolphin/source

# 4. Update dolphin.lock.json by hand (every field), then build, test and commit
```

## What CI checks

- **`tools/update-dolphin.py --check --offline`**, the `dolphin_lock` CTest test:
  - The recorded submodule commit is the lock's.
  - `.gitmodules` fetches from the lock's remote.
  - `externals.txt` matches the lock.
- **`tools/update-dolphin.py --check`**, on every push: also that upstream's tag still points
  where the lock says, and that the pinned commit contains it and no newer release tag.
- **The `Dolphin core` jobs**, on every push: build the pinned core with
  `tools/install-dolphin.py` on Linux, Windows and macOS (cached until the pin or the build
  settings change). On Linux they also run a GameCube test program with it.
- **Once a week:** `--list --newer` opens an issue when there's a newer release tag. It never
  updates by itself: an update needs a build, the tests and a person.
