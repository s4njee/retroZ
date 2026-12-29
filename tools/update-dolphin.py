#!/usr/bin/env python3
"""Moves retroZ's Dolphin submodule to a Dolphin release tag (docs/dolphin-plan.md, section 4).

The submodule, cores/dolphin/source, is the libretro fork of Dolphin (libretro/dolphin), which
merges upstream Dolphin's release tags. "Dolphin 2609b" means the newest commit in the fork's
master that contains upstream's tag 2609b and no newer release tag: the tag with every libretro
fix made for it.

    python3 tools/update-dolphin.py 2609b             move to Dolphin 2609b
    python3 tools/update-dolphin.py --list            release tags, and which the fork carries
    python3 tools/update-dolphin.py --list --newer    only tags newer than the pinned one
    python3 tools/update-dolphin.py --check           the submodule, lock and tag agree (CI)
    python3 tools/update-dolphin.py --check --offline the same without the network (CTest)
    python3 tools/update-dolphin.py 2606a --merge     merge a tag the fork doesn't carry, in a
                                                      work clone, for building and testing
    python3 tools/update-dolphin.py 2606a --merge --push URL --work DIR
                                                      push that merge to a retroZ-owned fork of
                                                      libretro/dolphin and move to it

It only uses git and the Python standard library. Network access goes to github.com.
"""

import argparse
import json
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUBMODULE = "cores/dolphin/source"
SOURCE = ROOT / SUBMODULE
LOCK = ROOT / "cores" / "dolphin" / "dolphin.lock.json"
EXTERNALS = ROOT / "cores" / "dolphin" / "externals.txt"
UPSTREAM = "https://github.com/dolphin-emu/dolphin"
FORK = "https://github.com/libretro/dolphin"
FORK_BRANCH = "master"
# Release tags are YYMM with an optional hotfix letter. Older ones than this haven't been built
# with retroZ (docs/dolphin-spike.md).
RELEASE = re.compile(r"^(\d{4})([a-z]?)$")
OLDEST = "2412"
# What the fork adds: a commit with this directory has the libretro core in it.
CORE_DIR = "Source/Core/DolphinLibretro"


class Failure(Exception):
    pass


SKIPPED = 77  # CTest's skip code


def git(*args, cwd=ROOT, check=True):
    result = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if check and result.returncode != 0:
        raise Failure(f"git {' '.join(args)} failed:\n{result.stderr.strip()}")
    return result.stdout.strip()


def release_key(tag):
    m = RELEASE.match(tag)
    return (int(m.group(1)), m.group(2)) if m else None


def is_release(tag):
    return release_key(tag) is not None


def upstream_tags():
    """Every upstream release tag: name -> (tag object, the commit it points to)."""
    out = git("ls-remote", "--tags", UPSTREAM)
    objects, commits = {}, {}
    for line in out.splitlines():
        sha, ref = line.split("\t")
        name = ref.removeprefix("refs/tags/")
        if name.endswith("^{}"):
            commits[name[:-3]] = sha
        else:
            objects[name] = sha
    tags = {}
    for name, obj in objects.items():
        if is_release(name):
            tags[name] = (obj, commits.get(name, obj))  # a lightweight tag is its commit
    return tags


def newer_tags(tag, tags):
    key = release_key(tag)
    return [t for t in tags if release_key(t) > key]


class History:
    """A commits-only clone of a fork, with upstream's release tags, for working out which
    commit carries which tag. Nothing but commits is downloaded (--filter=tree:0)."""

    def __init__(self, url, tags):
        self.dir = Path(tempfile.mkdtemp(prefix="retroz-dolphin-history-"))
        print(f"Reading {url}'s history (commits only)...", file=sys.stderr)
        git("clone", "--quiet", "--filter=tree:0", "--no-checkout", "--single-branch",
            "--branch", FORK_BRANCH, url, str(self.dir))
        # Upstream is a promisor remote too, so git doesn't go looking for the trees its
        # commits-only pack leaves out (one request at a time, from the fork).
        git("remote", "add", "upstream", UPSTREAM, cwd=self.dir)
        git("config", "remote.upstream.promisor", "true", cwd=self.dir)
        git("config", "remote.upstream.partialclonefilter", "tree:0", cwd=self.dir)
        git("fetch", "--quiet", "--no-tags", "--filter=tree:0", "upstream",
            *[f"+refs/tags/{t}:refs/tags/{t}" for t in tags], cwd=self.dir)
        self._descendants = {}
        self._tag_commits = [tags[t][1] for t in tags]
        self._tagged = None  # every commit in upstream's tagged history

    def close(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def contains(self, ancestor, commit):
        return subprocess.run(["git", "merge-base", "--is-ancestor", ancestor, commit],
                              cwd=self.dir, capture_output=True).returncode == 0

    def descendants(self, tag_commit):
        """The fork's commits that contain tag_commit (the commit itself excluded)."""
        if tag_commit not in self._descendants:
            out = git("rev-list", "--ancestry-path", f"{tag_commit}..{FORK_BRANCH}",
                      cwd=self.dir) if self.contains(tag_commit, FORK_BRANCH) else ""
            self._descendants[tag_commit] = set(out.splitlines())
        return self._descendants[tag_commit]

    def has_core(self, commit):
        """Whether the commit has the libretro core in it: the fork's own commits do, upstream's
        don't. This fetches a few small trees for that commit."""
        return subprocess.run(["git", "cat-file", "-e", f"{commit}:{CORE_DIR}"], cwd=self.dir,
                              capture_output=True).returncode == 0

    def newest_without(self, tag, tags, candidates):
        """The first of `candidates` (newest first) that has the libretro core and contains no
        release tag newer than `tag`, or None."""
        blocked = set()
        for newer in newer_tags(tag, tags):
            blocked |= self.descendants(tags[newer][1])
        return next((c for c in candidates if c not in blocked and self.has_core(c)), None)

    def fork_commits(self, *range_args):
        """Commits of the fork in a range, newest first, leaving out upstream's tagged history.
        (Excluding the tags in the same rev-list would change what --ancestry-path means.)"""
        if self._tagged is None:
            self._tagged = set(git("rev-list", *self._tag_commits, cwd=self.dir).splitlines())
        return [c for c in git("rev-list", "--topo-order", *range_args,
                               cwd=self.dir).splitlines() if c not in self._tagged]

    def commit_for(self, tag, tags):
        """The fork commit for `tag`: the newest one containing it and no newer release tag.
        None if the fork doesn't carry it. The fork often merges several tags in one pull
        request, so the answer can be a "Merge tag" commit on that request's branch."""
        tag_commit = tags[tag][1]
        if not self.descendants(tag_commit):
            return None
        return self.newest_without(
            tag, tags, self.fork_commits("--ancestry-path", f"{tag_commit}..{FORK_BRANCH}"))

    def merge_base_for(self, tag, tags):
        """Where to merge a tag the fork doesn't carry: its newest commit containing no newer
        release tag."""
        base = self.newest_without(tag, tags, self.fork_commits(FORK_BRANCH))
        if base is None:
            raise Failure(f"every commit of {FORK} contains a tag newer than {tag}")
        return base

    def commit_date(self, commit):
        return git("show", "-s", "--format=%cs", commit, cwd=self.dir)


def read_lock():
    return json.loads(LOCK.read_text(encoding="utf-8")) if LOCK.exists() else None


def externals_paths():
    if not EXTERNALS.exists():
        return []
    paths = []
    for line in EXTERNALS.read_text(encoding="utf-8").splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            paths.append(line)
    return paths


def gitlink():
    """The submodule commit retroZ's index records."""
    out = git("ls-files", "--stage", "--", SUBMODULE)
    return out.split()[1] if out else None


def submodule_url():
    return git("config", "-f", ".gitmodules", f"submodule.{SUBMODULE}.url", check=False)


def set_submodule_url(url):
    if submodule_url() != url:
        git("config", "-f", ".gitmodules", f"submodule.{SUBMODULE}.url", url)
        git("submodule", "sync", "--quiet", "--", SUBMODULE)
        print(f"The submodule now fetches from {url}.")


def move_submodule(commit, url):
    if not (SOURCE / ".git").exists():
        raise Failure(f"{SUBMODULE} isn't checked out: run "
                      f"`git submodule update --init --depth 1 -- {SUBMODULE}` first")
    set_submodule_url(url)
    git("fetch", "--quiet", "--depth", "1", "origin", commit, cwd=SOURCE)
    git("checkout", "--quiet", "--detach", commit, cwd=SOURCE)
    for path in externals_paths():
        git("submodule", "update", "--init", "--depth", "1", "--", path, cwd=SOURCE)
    git("add", SUBMODULE)


def tree_of(commit, path):
    return git("rev-parse", f"{commit}:{path}", cwd=SOURCE, check=False) or None


def write_lock(tag, tags, commit, date, url):
    externals = {}
    for path in externals_paths():
        out = git("ls-tree", commit, "--", path, cwd=SOURCE)
        if not out:
            raise Failure(f"{path} (externals.txt) isn't a submodule of Dolphin at {commit[:10]}")
        externals[path] = out.split()[2]
    lock = {
        "comment": "Dolphin's pinned version. Written by tools/update-dolphin.py; see "
                   "cores/dolphin/UPDATING.md.",
        "tag": tag,
        "tag_object": tags[tag][0],
        "tag_commit": tags[tag][1],
        "commit": commit,
        "commit_date": date,
        "remote": url,
        "externals": externals,
        "sys_tree": tree_of(commit, "Data/Sys"),
    }
    LOCK.write_text(json.dumps(lock, indent=2) + "\n", encoding="utf-8")
    return lock


def summary(old, new):
    print()
    if old and old.get("tag") != new["tag"]:
        print(f"Dolphin {old['tag']} -> {new['tag']}")
    else:
        print(f"Dolphin {new['tag']}")
    print(f"  fork commit  {new['commit'][:12]} ({new['commit_date']}) from {new['remote']}")
    print(f"  changelog    https://dolphin-emu.org/download/release/{new['tag']}/")
    if old:
        if old.get("sys_tree") != new["sys_tree"]:
            print("  Data/Sys changed: packages ship the new one with the core.")
        before, after = old.get("externals", {}), new["externals"]
        for path in sorted(set(before) | set(after)):
            if before.get(path) != after.get(path):
                print(f"  external {path}: {before.get(path, 'none')[:10]} -> "
                      f"{after.get(path, 'none')[:10]} (check its license)")
        if old.get("tag") != new["tag"]:
            print("  Savestates from the old version won't load in the new one: say so in the "
                  "release notes.")
    print()
    print("Next: build the core and run the tests, then commit cores/dolphin "
          "(cores/dolphin/UPDATING.md).")


def check_tag_allowed(tag, allow_old):
    if not is_release(tag):
        raise Failure(f"{tag!r} isn't a Dolphin release tag (YYMM, with an optional letter)")
    if release_key(tag) < release_key(OLDEST) and not allow_old:
        raise Failure(f"{tag} is older than {OLDEST}, the oldest tag retroZ has checked "
                      "(--allow-old to try anyway)")


def update(tag, allow_old):
    check_tag_allowed(tag, allow_old)
    tags = upstream_tags()
    if tag not in tags:
        raise Failure(f"upstream Dolphin has no tag {tag}")
    history = History(FORK, tags)
    try:
        commit = history.commit_for(tag, tags)
        if commit is None:
            raise Failure(f"{FORK} doesn't carry {tag} yet. Wait for it, or merge it yourself: "
                          f"tools/update-dolphin.py {tag} --merge (UPDATING.md)")
        date = history.commit_date(commit)
    finally:
        history.close()
    old = read_lock()
    move_submodule(commit, FORK)
    summary(old, write_lock(tag, tags, commit, date, FORK))


def merge(tag, allow_old, work, push):
    check_tag_allowed(tag, allow_old)
    tags = upstream_tags()
    if tag not in tags:
        raise Failure(f"upstream Dolphin has no tag {tag}")
    branch = f"retroz/{tag}"
    if work and (Path(work) / ".git").exists():
        work = Path(work)
        print(f"Using the merge in {work}.")
    else:
        work = Path(work) if work else Path(tempfile.mkdtemp(prefix=f"retroz-dolphin-{tag}-"))
        history = History(FORK, tags)
        try:
            if history.commit_for(tag, tags):
                raise Failure(f"{FORK} already carries {tag}: run without --merge")
            base = history.merge_base_for(tag, tags)
        finally:
            history.close()
        print(f"Merging {tag} into {FORK} at {base[:12]}, in {work} (this downloads the source)...")
        git("clone", "--quiet", "--filter=blob:none", "--no-checkout", FORK, str(work))
        git("fetch", "--quiet", "--no-tags", "--filter=blob:none", UPSTREAM,
            f"+refs/tags/{tag}:refs/tags/{tag}", cwd=work)
        git("checkout", "--quiet", "-b", branch, base, cwd=work)
        result = subprocess.run(["git", "merge", "--no-ff", "--no-edit", "-m",
                                 f"Merge tag '{tag}'", tag], cwd=work, capture_output=True,
                                text=True)
        if result.returncode != 0:
            raise Failure(f"the merge has conflicts. Resolve them in {work} (the fork's earlier "
                          f"'Merge tag' commits show how), commit, build and test, then run:\n"
                          f"  tools/update-dolphin.py {tag} --merge --work {work} --push URL")
        print(f"Merged {tag} cleanly on {branch} in {work}.")
    if git("rev-parse", "--abbrev-ref", "HEAD", cwd=work) != branch:
        raise Failure(f"{work} isn't on {branch}")
    if not subprocess.run(["git", "merge-base", "--is-ancestor", tags[tag][1], "HEAD"],
                          cwd=work).returncode == 0:
        raise Failure(f"{branch} in {work} doesn't contain {tag}")
    if not push:
        print(f"Build and test it (point the build at {work}), then run:\n"
              f"  tools/update-dolphin.py {tag} --merge --work {work} --push URL\n"
              f"where URL is a retroZ-owned fork of {FORK} (create it on GitHub first).")
        return
    commit = git("rev-parse", "HEAD", cwd=work)
    git("push", push, f"{branch}:refs/heads/{branch}", cwd=work)
    date = git("show", "-s", "--format=%cs", commit, cwd=work)
    old = read_lock()
    move_submodule(commit, push)
    summary(old, write_lock(tag, tags, commit, date, push))
    print(f"Offer {branch} to {FORK} as a pull request. Once the fork merges {tag} itself, the "
          "next update moves the submodule back to it.")


def list_tags(newer_only):
    tags = upstream_tags()
    lock = read_lock()
    pinned = lock["tag"] if lock else None
    history = History(FORK, tags)
    try:
        rows = []
        for tag in sorted(tags, key=release_key, reverse=True):
            if release_key(tag) < release_key(OLDEST):
                continue
            if newer_only and pinned and release_key(tag) <= release_key(pinned):
                continue
            commit = history.commit_for(tag, tags)
            state = f"in the fork at {commit[:12]}" if commit else "not merged by the fork"
            rows.append(f"{tag:<6} {state}{'   <- pinned' if tag == pinned else ''}")
    finally:
        history.close()
    print("\n".join(rows))


def check(offline):
    probe = subprocess.run(["git", "rev-parse", "--is-inside-work-tree"], cwd=ROOT,
                           capture_output=True, text=True)
    if probe.returncode != 0:
        print(f"git could not read the checkout: {probe.stderr.strip() or probe.returncode}")
        return SKIPPED
    problems = []
    lock = read_lock()
    if not lock:
        raise Failure(f"{LOCK.relative_to(ROOT)} is missing")
    link = gitlink()
    if link != lock["commit"]:
        problems.append(f"the submodule is at {link} but the lock says {lock['commit']}")
    if submodule_url() != lock["remote"]:
        problems.append(f".gitmodules fetches from {submodule_url()} but the lock says "
                        f"{lock['remote']}")
    if (SOURCE / ".git").exists():
        head = git("rev-parse", "HEAD", cwd=SOURCE)
        if head != lock["commit"]:
            problems.append(f"{SUBMODULE} has {head} checked out, not the pinned commit "
                            "(git submodule update)")
    if sorted(externals_paths()) != sorted(lock.get("externals", {})):
        problems.append("externals.txt and the lock list different Externals")
    if not offline and not problems:
        tags = upstream_tags()
        tag = lock["tag"]
        if tags.get(tag) != (lock["tag_object"], lock["tag_commit"]):
            problems.append(f"upstream's tag {tag} no longer points where the lock says")
        else:
            history = History(lock["remote"], tags)
            try:
                if not history.contains(lock["tag_commit"], lock["commit"]):
                    problems.append(f"the pinned commit doesn't contain {tag}")
                for newer in newer_tags(tag, tags):
                    if history.contains(tags[newer][1], lock["commit"]):
                        problems.append(f"the pinned commit already contains {newer}: the lock "
                                        "should say so")
            finally:
                history.close()
    if problems:
        raise Failure("Dolphin's pin is inconsistent:\n  " + "\n  ".join(problems))
    print(f"Dolphin {lock['tag']} at {lock['commit'][:12]}: consistent"
          f"{' (offline checks only)' if offline else ''}")


def main():
    parser = argparse.ArgumentParser(
        description="Move retroZ's Dolphin submodule to a release tag.",
        epilog="See cores/dolphin/UPDATING.md.")
    parser.add_argument("tag", nargs="?", help="a Dolphin release tag, such as 2609b")
    parser.add_argument("--list", action="store_true", help="list release tags")
    parser.add_argument("--newer", action="store_true",
                        help="with --list: only tags newer than the pinned one")
    parser.add_argument("--check", action="store_true", help="check the pin (CI)")
    parser.add_argument("--offline", action="store_true",
                        help="with --check: skip the checks that need the network")
    parser.add_argument("--merge", action="store_true",
                        help="merge a tag the fork doesn't carry yet")
    parser.add_argument("--work", help="with --merge: the work clone to make or reuse")
    parser.add_argument("--push", metavar="URL",
                        help="with --merge: push the merge to this fork and move to it")
    parser.add_argument("--allow-old", action="store_true",
                        help=f"allow tags older than {OLDEST}")
    args = parser.parse_args()
    try:
        if args.check:
            return check(args.offline) or 0
        elif args.list:
            list_tags(args.newer)
        elif args.tag and args.merge:
            merge(args.tag, args.allow_old, args.work, args.push)
        elif args.tag:
            update(args.tag, args.allow_old)
        else:
            parser.print_help()
            return 2
    except Failure as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
