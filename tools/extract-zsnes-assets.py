#!/usr/bin/env python3
"""Extract ZSNES 1.51 GUI data tables into a C++ header.

ZSNES's GUI is drawn from small tables in its assembly source: the 5x5 GUI font, the
ASCII-to-glyph map, the mouse pointer, window icons and the snow animation. This script
copies them verbatim so retroZ can draw the GUI pixel-for-pixel.

Usage:
    python3 tools/extract-zsnes-assets.py <zsnes-1.51-src-dir> [output.h]

<zsnes-1.51-src-dir> is the `src/` directory of the ZSNES 1.51 source (it contains
`gui/gui.asm` and `video/procvid.asm`). The default output is assets/zsnes/ZsnesData.h.
The data is GPL-2.0 (ZSNES Team); see assets/zsnes/PROVENANCE.md.
"""

import hashlib
import re
import sys
from pathlib import Path

# (C++ name, file, label, value type, expected count)
TABLES = [
    ("kMousePointer", "gui/gui.asm", "GUIMousePtr", "db", 64),
    ("kFont", "gui/gui.asm", "GUIFontData", "db", 705),
    ("kIconClose", "gui/gui.asm", "GUIIconDataClose", "db", 100),
    ("kIconButtonHole", "gui/gui.asm", "GUIIconDataButtonHole", "db", 100),
    ("kIconButtonFill", "gui/gui.asm", "GUIIconDataButtonFill", "db", 100),
    ("kIconSlideBar", "gui/gui.asm", "GUIIconDataSlideBar", "db", 100),
    ("kIconCheckBoxUnchecked", "gui/gui.asm", "GUIIconDataCheckBoxUC", "db", 100),
    ("kIconCheckBoxChecked", "gui/gui.asm", "GUIIconDataCheckBoxC", "db", 100),
    ("kIconUpArrow", "gui/gui.asm", "GUIIconDataUpArrow", "db", 100),
    ("kIconDownArrow", "gui/gui.asm", "GUIIconDataDownArrow", "db", 100),
    ("kSnowData", "gui/gui.asm", "SnowData", "dw", 800),
    ("kSnowVelDist", "gui/gui.asm", "SnowVelDist", "db", 800),
    ("kGrayTable", "gui/gui.asm", ".multab", "db", 48),
    ("kAsciiToFont", "video/procvid.asm", "ASCII2Font", "db", 256),
    # The 8x8 font of in-game messages (48 glyphs; ASCII2Font entries past 2Fh had none).
    ("kGameFont", "video/procvid.asm", "FontData", "db", 384),
    # The water effect's fixed-point sine and cosine (C arrays, not assembly).
    ("kFSin", "effects/fixsin.h", "FSinTab", "c-int", 2048),
    ("kFCos", "effects/fixsin.h", "FCosTab", "c-int", 2048),
]

LABEL_RE = re.compile(r"^\s*(?:NEWSYM\s+)?([.A-Za-z_][A-Za-z0-9_]*)\s*(?::|,|$|\s+d[bwd]\s)", re.IGNORECASE)
DATA_RE = re.compile(r"^\s*(db|dw|dd)\s+(.*)$", re.IGNORECASE)


def parse_value(token):
    token = token.strip()
    if not token:
        return None  # NASM tolerates a trailing comma
    t = token.lower()
    if t.endswith("b") and set(t[:-1]) <= {"0", "1"}:
        return int(t[:-1], 2)
    if t.endswith("h"):
        return int(t[:-1], 16)
    if t.startswith("0x"):
        return int(t, 16)
    return int(t, 10)


def strip_comment(line):
    return line.split(";", 1)[0]


def extract(path, label, kind, count):
    lines = path.read_text(encoding="latin-1").splitlines()
    start = None
    for i, line in enumerate(lines):
        m = LABEL_RE.match(strip_comment(line))
        if m and m.group(1) == label:
            start = i
            break
    if start is None:
        sys.exit(f"{path}: label {label} not found")

    values = []
    first_line = None
    last_line = None
    # The label line itself may carry data (e.g. ".multab db 1,1,...").
    i = start
    head = strip_comment(lines[i])
    m = re.match(r"^\s*(?:NEWSYM\s+)?[.A-Za-z_][A-Za-z0-9_]*\s*:?\s*(db|dw|dd)\s+(.*)$", head)
    if m:
        lines_to_scan = [(i, m.group(1), m.group(2))]
    else:
        lines_to_scan = []
    i += 1
    while i < len(lines):
        body = strip_comment(lines[i])
        d = DATA_RE.match(body)
        if not d:
            if body.strip() == "":
                i += 1
                if lines_to_scan:
                    continue
                continue
            break
        lines_to_scan.append((i, d.group(1), d.group(2)))
        i += 1

    for line_no, directive, operands in lines_to_scan:
        if directive.lower() != kind:
            sys.exit(f"{path}:{line_no + 1}: expected {kind} in {label}, found {directive}")
        for token in operands.split(","):
            v = parse_value(token)
            if v is not None:
                values.append(v)
        if first_line is None:
            first_line = line_no + 1
        last_line = line_no + 1

    if len(values) != count:
        sys.exit(f"{path}: {label} has {len(values)} values, expected {count}")
    return values, first_line, last_line


def extract_c_array(path, label, count):
    """Reads `int label[N] = { ... };` from a C file."""
    lines = path.read_text(encoding="latin-1").splitlines()
    start = next((i for i, l in enumerate(lines) if re.match(rf"^\s*(?:static\s+)?(?:const\s+)?int\s+{label}\s*\[", l)), None)
    if start is None:
        sys.exit(f"{path}: array {label} not found")
    values = []
    i = start
    text = ""
    while True:
        text += lines[i] + "\n"
        if "};" in lines[i]:
            break
        i += 1
    body = text[text.index("{") + 1:text.index("}")]
    for token in body.split(","):
        token = token.strip()
        if token:
            values.append(int(token, 0))
    if len(values) != count:
        sys.exit(f"{path}: {label} has {len(values)} values, expected {count}")
    return values, start + 1, i + 1


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    src = Path(sys.argv[1])
    out = Path(sys.argv[2]) if len(sys.argv) == 3 else Path(__file__).resolve().parent.parent / "assets/zsnes/ZsnesData.h"

    parts = []
    provenance = []
    for name, rel, label, kind, count in TABLES:
        path = src / rel
        if kind == "c-int":
            values, first, last = extract_c_array(path, label, count)
            ctype = "std::int32_t"
        else:
            values, first, last = extract(path, label, kind, count)
            ctype = "std::uint16_t" if kind == "dw" else "std::uint8_t"
        rows = []
        per_row = 16
        for k in range(0, len(values), per_row):
            rows.append("    " + ", ".join(str(v) for v in values[k:k + per_row]) + ",")
        parts.append(
            f"// {label}, {rel} lines {first}-{last}\n"
            f"inline constexpr std::array<{ctype}, {count}> {name} = {{\n" + "\n".join(rows) + "\n};\n"
        )
        provenance.append((name, rel, label, first, last))

    digests = {}
    for rel in sorted({t[1] for t in TABLES}):
        digests[rel] = hashlib.sha256((src / rel).read_bytes()).hexdigest()

    header = [
        "// Generated by tools/extract-zsnes-assets.py from the ZSNES 1.51 source. Do not edit.",
        "//",
        "// Copyright (C) 1997-2007 ZSNES Team. Licensed under the GNU General Public License",
        "// version 2 (see assets/zsnes/PROVENANCE.md).",
        "//",
    ]
    for rel, digest in digests.items():
        header.append(f"// {rel} sha256 {digest}")
    header += [
        "// clang-format off",
        "#pragma once",
        "",
        "#include <array>",
        "#include <cstdint>",
        "",
        "namespace retroz::gui::zsnes_data {",
        "",
    ]
    text = "\n".join(header) + "\n" + "\n".join(parts) + "\n} // namespace retroz::gui::zsnes_data\n"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {out}")
    for name, rel, label, first, last in provenance:
        print(f"  {name:24} {rel}:{first}-{last} ({label})")


if __name__ == "__main__":
    main()
