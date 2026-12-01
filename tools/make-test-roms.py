#!/usr/bin/env python3
"""Write tiny test ROMs that only loop forever, for checking that cores load and run.

Usage:
    python3 tools/make-test-roms.py OUTPUT_DIR

Writes loop.sfc (SNES LoROM), loop.nes (iNES, mapper 0), loop.gb (Game Boy) and loop.gba.
Each is a valid header plus a single branch-to-self instruction. They are written from
scratch for retroZ's packaging tests and contain no third-party code or data.
"""

import struct
import sys
from pathlib import Path


def snes():
    rom = bytearray(32 * 1024)
    rom[0:2] = b"\x80\xfe"  # $8000: BRA -2
    header = 0x7FC0
    rom[header:header + 21] = b"RETROZ LOOP TEST".ljust(21)
    rom[header + 0x15] = 0x20  # LoROM, slow
    rom[header + 0x16] = 0x00  # ROM only
    rom[header + 0x17] = 0x08  # 256 KiB declared (smallest common value)
    rom[header + 0x18] = 0x00  # no SRAM
    rom[header + 0x19] = 0x01  # North America
    rom[header + 0x1A] = 0x00
    rom[header + 0x1B] = 0x00
    struct.pack_into("<H", rom, 0x7FFC, 0x8000)  # emulation-mode RESET vector
    struct.pack_into("<HH", rom, 0x7FDC, 0xFFFF, 0x0000)
    checksum = sum(rom) & 0xFFFF
    struct.pack_into("<HH", rom, 0x7FDC, checksum ^ 0xFFFF, checksum)
    return bytes(rom)


def nes():
    header = b"NES\x1a" + bytes([1, 1, 0, 0]) + bytes(8)  # 16 KiB PRG, 8 KiB CHR, mapper 0
    prg = bytearray(16 * 1024)
    prg[0:3] = b"\x4c\x00\xc0"  # $C000: JMP $C000
    struct.pack_into("<HHH", prg, 0x3FFA, 0xC000, 0xC000, 0xC000)  # NMI, RESET, IRQ
    return header + bytes(prg) + bytes(8 * 1024)


def gb():
    rom = bytearray(32 * 1024)
    rom[0x100:0x104] = b"\x00\xc3\x50\x01"  # NOP; JP $0150
    rom[0x134:0x144] = b"RETROZ LOOP".ljust(16, b"\0")
    rom[0x147] = 0x00  # ROM only
    rom[0x148] = 0x00  # 32 KiB
    rom[0x149] = 0x00  # no RAM
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF  # header checksum
    rom[0x150:0x152] = b"\x18\xfe"  # JR -2
    return bytes(rom)


def gba():
    rom = bytearray(1024)
    rom[0:4] = struct.pack("<I", 0xEAFFFFFE)  # B . (ARM)
    rom[0xA0:0xAC] = b"RETROZ LOOP\0"
    rom[0xAC:0xB0] = b"RZLE"
    rom[0xB0:0xB2] = b"00"
    rom[0xB2] = 0x96  # fixed value
    rom[0xBD] = (-sum(rom[0xA0:0xBD]) - 0x19) & 0xFF  # header checksum
    return bytes(rom)


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip(), file=sys.stderr)
        sys.exit(2)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, data in (("loop.sfc", snes()), ("loop.nes", nes()), ("loop.gb", gb()),
                       ("loop.gba", gba())):
        (out / name).write_bytes(data)


if __name__ == "__main__":
    main()
