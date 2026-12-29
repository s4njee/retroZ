#!/usr/bin/env python3
"""Create submissions from verified, versioned release artifacts."""
import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import re
import sys
import zipfile
from xml.etree import ElementTree as XML

TAG = re.compile(r"v(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)")
REPO = "https://github.com/s4njee/retroZ"
IDENTIFIER = "s4njee.retroZ"
SCHEMA_VERSION = "1.10.0"
ROOT = Path(__file__).resolve().parents[2]
TEMPLATES = Path(__file__).resolve().parent


def verified(directory, name):
    asset = directory / name
    checksum = (directory / f"{name}.sha256").read_text(encoding="utf-8").strip().split()
    if len(checksum) != 2 or not re.fullmatch(r"[0-9a-fA-F]{64}", checksum[0]) or checksum[1] != name:
        raise ValueError(f"Invalid checksum file for {name}")
    hash_value = hashlib.sha256()
    with asset.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            hash_value.update(block)
    digest = hash_value.hexdigest()
    if digest != checksum[0].lower():
        raise ValueError(f"Checksum does not match {name}")
    return asset, digest


def no_cores_zip(asset, expected):
    with zipfile.ZipFile(asset) as archive:
        if expected not in archive.namelist():
            raise ValueError(f"{asset.name} does not contain {expected}")
        if any(re.search(r"_libretro\.(?:dll|dylib|so)$", name, re.I)
               for name in archive.namelist()):
            raise ValueError(f"{asset.name} contains a libretro core")


def render(template, values):
    text = (TEMPLATES / template).read_text(encoding="utf-8")
    for key, value in values.items():
        text = text.replace(f"@{key}@", value)
    if re.search(r"@[A-Z_]+@", text):
        raise ValueError(f"Missing substitution in {template}")
    return text


def write(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8", newline="\n") as stream:
        stream.write(text)


def flathub(out, tag, release_date, url, digest):
    # Reuse the verified X8 build recipe, with the release tarball as its only retroZ source.
    manifest = ROOT / "packaging/flatpak/io.github.s4njee.retroz.yml"
    content = manifest.read_text(encoding="utf-8")
    content, count = re.subn(r"(?ms)^add-extensions:\n.+?(?=^cleanup:)", "", content)
    if count != 1 or "      - type: dir\n" not in content:
        raise ValueError("The X8 manifest changed. Review the Flathub source and core settings.")
    start = content.index("      - type: dir\n")
    content = content[:start] + (
        f"      - type: archive\n        url: {url}\n"
        f"        archive-type: tar-gzip\n        sha256: {digest}\n"
    )
    content = content.replace("  - --require-version=1.16.0\n", "")
    metadata_name = "io.github.s4njee.retroz.metainfo.xml"
    metadata = XML.parse(manifest.with_name(metadata_name)).getroot()
    releases = XML.SubElement(metadata, "releases")
    release = XML.SubElement(releases, "release", version=tag[1:], date=release_date)
    XML.SubElement(release, "url", type="details").text = f"{REPO}/releases/tag/{tag}"
    screenshots = XML.SubElement(metadata, "screenshots")
    screenshot = XML.SubElement(screenshots, "screenshot", type="default")
    XML.SubElement(screenshot, "image").text = (
        f"https://raw.githubusercontent.com/s4njee/retroZ/{tag}/docs/screenshots/load-game.png"
    )
    XML.SubElement(screenshot, "caption").text = "Browsing games in the classic interface"
    XML.indent(metadata, space="  ")
    write(out / metadata_name, '<?xml version="1.0" encoding="UTF-8"?>\n' +
          XML.tostring(metadata, encoding="unicode") + "\n")
    # The local metadata overlays the version-independent file from the source archive.
    content += (f"      - type: file\n        path: {metadata_name}\n"
                "        dest: packaging/flatpak\n")
    write(out / manifest.name, content)


def winget(out, version, url, digest):
    base = {"PackageIdentifier": IDENTIFIER, "PackageVersion": version}
    data = {
        "version": ("", {"DefaultLocale": "en-US"}),
        "installer": (".installer", {
            "InstallerType": "zip", "NestedInstallerType": "portable", "Scope": "user",
            "NestedInstallerFiles": [{"RelativeFilePath": "retroZ/retroz.exe",
                                      "PortableCommandAlias": "retroz"}],
            "Installers": [{"Architecture": "x64", "InstallerUrl": url,
                            "InstallerSha256": digest.upper()}],
        }),
        "defaultLocale": (".locale.en-US", {
            "PackageLocale": "en-US", "Publisher": "s4njee", "PublisherUrl": REPO,
            "PackageName": "retroZ", "PackageUrl": REPO, "License": "GPL-2.0-only",
            "LicenseUrl": f"{REPO}/blob/v{version}/LICENSE",
            "ShortDescription": "Desktop frontend for libretro emulators.",
        }),
    }
    out = out / "manifests" / "s" / "s4njee" / "retroZ" / version
    for kind, (suffix, fields) in data.items():
        schema = ("https://aka.ms/winget-manifest." + kind + "." + SCHEMA_VERSION + ".schema.json")
        # JSON-style quoted strings keep YAML's scalar types unambiguous.
        lines = [f"# yaml-language-server: $schema={schema}"]
        for key, value in (base | fields | {"ManifestType": kind, "ManifestVersion": SCHEMA_VERSION}).items():
            lines.append(f"{key}: {json.dumps(value, ensure_ascii=False)}")
        write(out / f"{IDENTIFIER}{suffix}.yaml", "\n".join(lines) + "\n")


def generate(tag, assets, out, maintainer, release_date):
    if not TAG.fullmatch(tag):
        raise ValueError("Expected a stable vMAJOR.MINOR.PATCH tag")
    # Keep the maintainer declaration a single comment in the generated PKGBUILD.
    if not maintainer or any(c in maintainer for c in "\r\n"):
        raise ValueError("Expected one AUR maintainer line")
    if date.fromisoformat(release_date).isoformat() != release_date:
        raise ValueError("Expected an ISO release date")
    version = tag[1:]
    prefix = f"retroZ-{version}"
    source, source_sha = verified(assets, f"{prefix}-source.tar.gz")
    mac, mac_sha = verified(assets, f"{prefix}-macos-arm64.zip")
    win, win_sha = verified(assets, f"{prefix}-windows-x86_64.zip")
    for arch in ("x86_64", "aarch64"):
        verified(assets, f"{prefix}-{arch}.AppImage")
    no_cores_zip(mac, "retroZ.app/Contents/MacOS/retroz")
    no_cores_zip(win, "retroZ/retroz.exe")
    base = f"{REPO}/releases/download/{tag}"
    values = {
        "VERSION": version, "MAINTAINER": maintainer,
        "SOURCE_URL": f"{base}/{source.name}", "SOURCE_SHA": source_sha,
        "MAC_URL": f"{base}/{mac.name}", "MAC_SHA": mac_sha,
    }
    write(out / "aur/PKGBUILD", render("PKGBUILD.in", values))
    write(out / "homebrew/Casks/r/retroz.rb", render("retroz.rb.in", values))
    flathub(out / "flathub", tag, release_date, values["SOURCE_URL"], source_sha)
    winget(out / "winget", version, f"{base}/{win.name}", win_sha)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--release-date", required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--aur-maintainer", default="retroZ release maintainers")
    args = parser.parse_args()
    try:
        generate(args.tag, args.assets, args.out, args.aur_maintainer, args.release_date)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        print(f"generate: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
