"""Exercise Windows release promotion offline with a local GitHub CLI fixture."""

from copy import deepcopy
from hashlib import sha256
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TAG = "v0.1.0-rc.1"
ZIP = "retroZ-0.1.0-rc.1-windows-x64.zip"
SHA = f"{ZIP}.sha256"
COMMIT = "a" * 40
REPOSITORY = "fixture/retroz"


def fake_gh(args):
    root = Path(os.environ["RETROZ_RELEASE_FIXTURE"])
    mode = os.environ["RETROZ_FIXTURE_MODE"]
    published = root / "published"
    if args[0] == "api":
        endpoint = next(arg for arg in args if arg.startswith("repos/"))
        if "/git/ref/tags/" in endpoint:
            print(json.dumps({"type": "tag", "sha": "b" * 40}))
        elif "/git/tags/" in endpoint:
            print(json.dumps({"type": "commit", "sha": COMMIT}))
        elif "/jobs?" in endpoint:
            assert "filter=all" in endpoint
            if mode != "smoke-missing":
                print(json.dumps({
                    "run_attempt": 2,
                    "conclusion": "skipped" if mode == "smoke-skipped" else "success",
                }))
                print(json.dumps({"run_attempt": 1, "conclusion": "success"}))
        else:
            print(json.dumps({
                "path": f".github/workflows/package.yml@refs/tags/{TAG}",
                "event": "workflow_dispatch" if mode == "dispatched" else "push",
                "head_repository": {"full_name": "fixture/fork" if mode == "fork" else REPOSITORY},
                "head_sha": "c" * 40 if mode == "wrong-commit" else COMMIT,
                "conclusion": "success",
                "run_attempt": 3,
            }))
    elif args[:2] == ["run", "download"]:
        name = args[args.index("--name") + 1]
        shutil.copytree(root / name, args[args.index("--dir") + 1])
    elif args[:2] == ["release", "view"]:
        print(*[asset.name for asset in published.iterdir()], sep="\n")
    elif args[:2] == ["release", "upload"]:
        with (root / "uploads").open("a", encoding="utf-8") as log:
            for path in args[3:]:
                asset = Path(path)
                print(asset.name, file=log)
                if mode == "corrupt-published" and asset.name == ZIP:
                    (published / asset.name).write_bytes(b"changed after upload")
                else:
                    shutil.copyfile(asset, published / asset.name)
    elif args[:2] == ["release", "download"]:
        directory = Path(args[args.index("--dir") + 1])
        directory.mkdir(exist_ok=True)
        for index, arg in enumerate(args):
            if arg == "--pattern":
                shutil.copyfile(published / args[index + 1], directory / args[index + 1])
    else:
        raise SystemExit(f"Unexpected GitHub CLI call {args}")


def check_release(root):
    shim = root / "gh"
    shim.write_text(f"#!/bin/sh\nexec {shlex.quote(sys.executable)} "
                    f"{shlex.quote(str(Path(__file__).resolve()))} gh \"$@\"\n", encoding="utf-8")
    shim.chmod(0o755)
    env = {**os.environ, "RETROZ_RELEASE_FIXTURE": str(root), "GH_REPO": REPOSITORY,
           "PATH": f"{root}{os.pathsep}{os.environ['PATH']}"}
    env.pop("GH_TOKEN", None)
    candidate = root / "windows-x64-1"
    untested_candidate = root / "windows-x64-2"
    smoke = root / "windows-x64-smoke-logs-2"
    published = root / "published"
    for directory in (candidate, untested_candidate, smoke, published):
        directory.mkdir()
    zip_bytes = b"fixture bytes of a qualified Windows ZIP"
    digest = sha256(zip_bytes).hexdigest()
    (candidate / ZIP).write_bytes(zip_bytes)
    (candidate / SHA).write_bytes(f"{digest}  {ZIP}\r\n".encode())
    untested_bytes = b"fixture bytes of a different Windows ZIP"
    (untested_candidate / ZIP).write_bytes(untested_bytes)
    (untested_candidate / SHA).write_text(f"{sha256(untested_bytes).hexdigest()}  {ZIP}\n",
                                         encoding="utf-8")
    artifact_record = smoke / "package-artifact.txt"
    artifact_record.write_bytes(b"windows-x64-1\r\n")
    receipt = smoke / "candidate.log"
    required_checks = ("zip-checksum", "package-contents", "core-free", "core-inventory",
                       "executable-version", "uninstalled-core", "headless-games", "windowed-opengl",
                       "bundled-shader", "shader-fallback", "library-stills", "portable-relocation",
                       "default-profile")
    mesen = "6" * 64
    receipt_lines = [f"Archive {ZIP}", f"SHA-256 {digest}", f"Version {TAG[1:]}", f"Mesen SHA-256 {mesen}",
                     *(f"Passed {check}: fixture" for check in required_checks),
                     "Unavailable long-path: fixture",
                     "Result passed"]
    expected_receipt = ("\r\n".join(receipt_lines) + "\r\n").encode()
    receipt.write_bytes(expected_receipt)
    qualification = root / "qualification.json"
    records = [{
        "tag": TAG, "package_run": "1234", "source_commit": COMMIT, "zip_sha256": digest,
        "windows": version, "edition": f"Windows {version} Pro", "build": build,
        "architecture": "x64", "standard_user": True, "offline": True, "clean_install": True,
        "graphics": [{"gpu": "Fixture GPU", "driver": "1.2.3.4"}],
        "refresh_hz": 60, "controller": "USB Xbox controller", "game": "2048.nes",
        "game_sha256": "4" * 64, "mesen_sha256": mesen, "recorded_utc": "2026-12-28T12:00:00Z",
        "checks": {
            "launcher": "passed", "first_move": "passed", "pause_resume": "passed",
            "controller": "passed", "save_reload": "passed",
            "upgrade": "unavailable", "upgrade_note": "There is no previous Windows release.",
        },
    } for version, build in ((10, 19045), (11, 26100))]

    def run(label, mode="ok", approved=digest, error=None, uploads=0, reports=None):
        ledger = root / "uploads"
        if ledger.exists():
            ledger.unlink()
        qualification.write_text(json.dumps(records if reports is None else reports), encoding="utf-8")
        result = subprocess.run(["bash", str(ROOT / "packaging/windows/publish-release.sh"),
                                 TAG, "1234", approved, str(qualification)],
                                env={**env, "RETROZ_FIXTURE_MODE": mode}, cwd=root,
                                capture_output=True, text=True, timeout=15)
        output = result.stdout + result.stderr
        if error:
            assert result.returncode != 0 and error in output, output
        else:
            assert result.returncode == 0 and "Verified published" in output, output
            assert (published / ZIP).read_bytes() == zip_bytes
        uploaded = ledger.read_text(encoding="utf-8").splitlines() if ledger.exists() else []
        assert len(uploaded) == uploads, (label, uploaded)
        print(f"{label} passed")

    run("wrong tagged commit", "wrong-commit", error="for the tagged commit")
    run("forked source", "fork", error="in this repository")
    run("no smoke job", "smoke-missing", error="pass its workflow smoke checks")
    run("newer skipped smoke job", "smoke-skipped", error="pass its workflow smoke checks")
    artifact_record.unlink()
    run("missing tested artifact name", error="identify the ZIP artifact it tested")
    artifact_record.write_bytes(b"windows-x64-unsigned-1\r\n")
    run("unsigned build artifact selected", error="identify the ZIP artifact it tested")
    artifact_record.write_bytes(b"windows-x64-3\r\n")
    run("artifact made after smoke job", error="identify the ZIP artifact it tested")
    artifact_record.write_bytes(b"windows-x64-2\r\n")
    run("another attempt's candidate", error="checksum must identify")
    artifact_record.write_bytes(b"windows-x64-1\r\n")
    run("unqualified digest", approved="1" * 64, error="passing offline records")
    wrong_digest = "1" * 64
    wrong_reports = [{**record, "zip_sha256": wrong_digest} for record in records]
    run("attested digest differs from candidate", approved=wrong_digest, reports=wrong_reports,
        error="checksum must identify")
    run("unstructured result reference", reports="see internal test notes", error="passing offline records")
    run("missing Windows 11 result", reports=records[:1], error="passing offline records")
    run("different Mesen core", reports=[records[0], {**records[1], "mesen_sha256": "7" * 64}],
        error="must use the Mesen DLL verified")
    for label, key, value in (
        ("different qualified ZIP", "zip_sha256", "5" * 64),
        ("different Package run", "package_run", "5678"),
        ("different source commit", "source_commit", "5" * 40),
        ("wrong Windows build", "build", 19045),
        ("machine left online", "offline", False),
        ("administrator account", "standard_user", False),
        ("different test ROM", "game_sha256", "5" * 64),
        ("missing graphics record", "graphics", []),
    ):
        invalid = [records[0], {**records[1], key: value}]
        run(label, reports=invalid, error="passing offline records")
    invalid = deepcopy(records)
    invalid[1]["checks"]["pause_resume"] = "failed"
    run("failed gameplay", reports=invalid, error="passing offline records")
    invalid = deepcopy(records)
    del invalid[1]["checks"]["upgrade_note"]
    run("unexplained unavailable upgrade", reports=invalid, error="passing offline records")
    receipt.write_bytes(expected_receipt.replace(digest.encode(), b"2" * 64))
    run("mismatched smoke digest", error="receipt does not match")
    receipt.write_bytes(expected_receipt.replace(f"Version {TAG[1:]}".encode(), b"Version 0.1.0"))
    run("mismatched release version", error="verify the exact release version")
    receipt.write_bytes(expected_receipt.replace(b"Result passed\r\n", b""))
    run("interrupted smoke receipt", error="completed passing run")
    receipt.write_bytes(expected_receipt.replace(b"Result passed", b"Result failed"))
    run("failed smoke receipt", error="completed passing run")
    receipt.write_bytes(expected_receipt.replace(b"Passed default-profile", b"Skipped default-profile"))
    run("required smoke check skipped", error="must show that default-profile passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed headless-games", b"Unavailable headless-games"))
    run("required smoke check unavailable", error="must show that headless-games passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed windowed-opengl", b"Skipped windowed-opengl"))
    run("windowed smoke omitted", error="must show that windowed-opengl passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed bundled-shader", b"Unavailable bundled-shader"))
    run("shader runtime unavailable", error="must show that bundled-shader passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed core-free: fixture\r\n", b""))
    run("tagged core policy not verified", error="must show that core-free passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed library-stills: fixture\r\n", b""))
    run("library stills not verified", error="must show that library-stills passed")
    receipt.write_bytes(expected_receipt.replace(b"Passed core-inventory: fixture\r\n",
                                                b"Passed core-inventory: fixture\r\n"
                                                b"Skipped core-inventory: duplicate\r\n"))
    run("conflicting smoke status", error="must show that core-inventory passed")
    receipt.write_bytes(expected_receipt)
    (candidate / ZIP).write_bytes(b"changed candidate")
    run("corrupt downloaded asset", error="FAILED")
    (candidate / ZIP).write_bytes(zip_bytes)
    run("corrupt uploaded asset", "corrupt-published", error="FAILED", uploads=2)
    (published / ZIP).unlink()
    (published / SHA).unlink()
    run("smoke rerun promotes previous attempt's tested candidate", "dispatched", uploads=2)
    run("idempotent retry")
    (published / SHA).unlink()
    run("partial upload retry", uploads=1)
    (published / ZIP).write_bytes(b"unrelated published ZIP")
    run("existing different asset", error="already exists with different bytes")
    assert (published / ZIP).read_bytes() == b"unrelated published ZIP"

    stable_archive = candidate / "retroZ-0.1.0-windows-x64.zip"
    stable_archive.write_bytes(zip_bytes)
    stable_receipt = [line.replace(ZIP, stable_archive.name).replace(f"Version {TAG[1:]}", "Version 0.1.0")
                      for line in receipt_lines]
    verify = ["bash", str(ROOT / "packaging/windows/verify-smoke-receipt.sh"),
              str(receipt), str(stable_archive), "0.1.0"]
    receipt.write_text("\n".join(stable_receipt) + "\n", encoding="utf-8")
    result = subprocess.run(verify, capture_output=True, text=True, timeout=15)
    assert result.returncode != 0 and "must show that authenticode passed" in result.stderr, result
    stable_receipt.insert(-1, "Passed authenticode: fixture")
    receipt.write_text("\n".join(stable_receipt) + "\n", encoding="utf-8")
    subprocess.run(verify, check=True, timeout=15)


if __name__ == "__main__":
    if sys.argv[1:2] == ["gh"]:
        fake_gh(sys.argv[2:])
    else:
        with tempfile.TemporaryDirectory(prefix="retroz-release-test-") as work:
            check_release(Path(work))
