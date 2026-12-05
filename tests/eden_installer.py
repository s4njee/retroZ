"""Use Git and CMake with a tiny stand-in source to test clean-clone and pin-update installs."""

import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory


def run(*args, cwd=None, env=None):
    return subprocess.check_output(args, cwd=cwd, env=env, text=True).strip()


def suitable(tool, minimum):
    if not shutil.which(tool):
        return False
    version = re.search(r"(\d+)\.(\d+)", run(tool, "--version"))
    return bool(version and tuple(map(int, version.groups())) >= minimum)


def main(installer):
    if not (shutil.which("git") and suitable("cmake", (3, 31)) and suitable("ninja", (1, 11))):
        return 77

    with TemporaryDirectory() as scratch:
        root = Path(scratch)
        source = root / "emulator source"
        project = root / "superproject"
        clone = root / "plain checkout"
        prefix = root / "custom install prefix"
        env = dict(os.environ, GIT_ALLOW_PROTOCOL="file",
                   GIT_AUTHOR_NAME="retroZ Test", GIT_AUTHOR_EMAIL="test@example.invalid",
                   GIT_COMMITTER_NAME="retroZ Test", GIT_COMMITTER_EMAIL="test@example.invalid")

        def git(repo, *args):
            return run("git", "-C", repo, *args, env=env)

        source.mkdir()
        project.mkdir()
        git(source, "init", "--initial-branch=master")
        (source / "CMakeLists.txt").write_text("""cmake_minimum_required(VERSION 3.31)
project(eden_installer_fixture C)
add_executable(eden eden.c)
install(TARGETS eden)
""", encoding="utf-8")

        def write_pin(label):
            (source / "eden.c").write_text(f'#include <stdio.h>\n'
                                          f'int main(void) {{ puts("{label}"); return 0; }}\n',
                                          encoding="utf-8")
            git(source, "add", "CMakeLists.txt", "eden.c")
            git(source, "commit", "-m", label)
            return git(source, "rev-parse", "HEAD")

        first = write_pin("first")
        git(project, "init", "--initial-branch=main")
        git(project, "submodule", "add", source.as_uri(), "eden")
        git(project, "submodule", "add", source.as_uri(), "other")
        git(project, "config", "-f", ".gitmodules", "submodule.eden.shallow", "true")
        (project / "tools").mkdir()
        shutil.copy2(installer, project / "tools/install-eden.py")
        git(project, "add", ".gitmodules", "tools/install-eden.py")
        git(project, "commit", "-m", "checkout installer fixture")
        git(root, "clone", "--no-recurse-submodules", project, clone)
        assert not (clone / "eden/.git").exists()

        def install(*options):
            return run(sys.executable, clone / "tools/install-eden.py", *options, cwd=root, env=env)

        install("--fetch-only")
        assert not (clone / "build/eden").exists()
        assert not (clone / "other/.git").exists()
        assert git(clone / "eden", "rev-parse", "HEAD") == first
        install("--install-to", prefix, "--jobs", "2")
        assert run(prefix / "bin/eden") == "first"

        second = write_pin("second")
        git(clone / "eden", "fetch", "--depth=1", "origin", "master")
        git(clone / "eden", "checkout", "--detach", "FETCH_HEAD")
        git(clone, "add", "eden")
        install("--install-to", prefix, "--jobs", "2")
        assert git(clone / "eden", "rev-parse", "HEAD") == second
        assert run(prefix / "bin/eden") == "second"

        git(clone, "restore", "--source=HEAD", "--staged", "--", "eden")
        install("--install-to", prefix, "--jobs", "2")
        assert git(clone / "eden", "rev-parse", "HEAD") == first
        assert run(prefix / "bin/eden") == "first"
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1]))
