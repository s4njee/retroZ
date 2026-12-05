#!/usr/bin/env python3
"""Write tiny test ROMs that only loop forever, for checking that cores load and run.

Usage:
    python3 tools/make-test-roms.py OUTPUT_DIR

Writes loop.sfc (SNES LoROM), loop.nes (iNES, mapper 0), loop.gb (Game Boy), loop.gba,
loop.nds (Nintendo DS), loop.dol (GameCube), wii-loop.elf (Wii) and loop.nro (Switch).
The DS ROM has the logo's fixed checksum but no Nintendo logo; melonDS DS boots it directly.
The GameCube and Wii programs count in RAM at 0x80400000. The NRO prints a boot marker
using OutputDebugString. All are written
from scratch for retroZ's packaging tests and contain no third-party code or data.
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


def crc16(data):
    """The DS header checksum: CRC-16 with the reflected polynomial 0xA001, start 0xFFFF."""
    crc = 0xFFFF
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0xA001 if crc & 1 else crc >> 1
    return crc


def nds():
    rom = bytearray(128 * 1024)
    rom[0x00:0x0C] = b"RETROZ LOOP\0"
    rom[0x0C:0x10] = b"RZLE"  # game code
    rom[0x10:0x12] = b"00"  # maker
    rom[0x14] = 0x00  # 128 KiB cartridge
    arm9, arm7 = 0x200, 0x300  # before 0x4000, as homebrew has it (no secure area)
    # ROM offset, entry, RAM address, size: each CPU's code is one "B ." at its entry.
    struct.pack_into("<IIII", rom, 0x20, arm9, 0x02000000, 0x02000000, 4)
    struct.pack_into("<IIII", rom, 0x30, arm7, 0x02380000, 0x02380000, 4)
    struct.pack_into("<II", rom, 0x80, len(rom), 0x4000)  # used ROM size, header size
    struct.pack_into("<I", rom, arm9, 0xEAFFFFFE)
    struct.pack_into("<I", rom, arm7, 0xEAFFFFFE)
    # melonDS DS checks the logo's checksum field, a fixed value, though not the logo itself.
    struct.pack_into("<H", rom, 0x15C, 0xCF56)
    struct.pack_into("<H", rom, 0x15E, crc16(rom[0:0x15E]))
    return bytes(rom)


def gamecube():
    """A DOL (the GameCube's executable format) that counts in RAM forever."""
    code = struct.pack(
        ">6I",
        0x3C608040,  # lis   r3, 0x8040        r3 = 0x80400000
        0x38800000,  # li    r4, 0
        0x38840001,  # loop: addi r4, r4, 1
        0x90830000,  #       stw  r4, 0(r3)
        0x4BFFFFF8,  #       b    loop
        0x60000000,  # nop (padding)
    )
    code = code.ljust(32, b"\0")  # sections are 32-byte aligned
    load = 0x80003100  # where homebrew DOLs usually start
    header = bytearray(0x100)
    struct.pack_into(">I", header, 0x00, 0x100)  # text section 0: file offset
    struct.pack_into(">I", header, 0x48, load)  # ...its load address
    struct.pack_into(">I", header, 0x90, len(code))  # ...its size
    struct.pack_into(">I", header, 0xE0, load)  # entry point
    return bytes(header) + code


def wii():
    """A big-endian PowerPC ELF that skips a Wii HID4 marker and runs the DOL loop."""
    code = struct.pack(">II", 0x48000008, 0x7C13FBA6) + gamecube()[0x100:]
    addr, text_offset, names_offset, section_offset = 0x80004000, 0x100, 0x140, 0x180
    elf = bytearray(section_offset + 3 * 40)
    elf[:16] = b"\x7fELF\x01\x02\x01" + bytes(9)
    struct.pack_into(">HHIIIIIHHHHHH", elf, 16, 2, 20, 1, addr, 52, section_offset, 0,
                     52, 32, 1, 40, 3, 2)
    struct.pack_into(">8I", elf, 52, 1, text_offset, addr, addr, len(code), len(code), 5, 4)
    elf[text_offset:text_offset + len(code)] = code
    names = b"\0.text\0.shstrtab\0"
    elf[names_offset:names_offset + len(names)] = names
    struct.pack_into(">10I", elf, section_offset + 40, 1, 1, 6, addr, text_offset,
                     len(code), 0, 0, 4, 0)
    struct.pack_into(">10I", elf, section_offset + 80, 7, 3, 0, 0, names_offset,
                     len(names), 0, 0, 1, 0)
    return bytes(elf)


def switch():
    """An AArch64 homebrew NRO that proves the guest reached its entry point."""
    rom = bytearray(0x3000)
    struct.pack_into("<I", rom, 0, 0x14000020)  # b 0x80 (skip the header)
    rom[8:16] = b"HOMEBREW"
    rom[16:20] = b"NRO0"
    struct.pack_into("<I", rom, 0x18, len(rom))
    struct.pack_into("<6I", rom, 0x20, 0, 0x1000, 0x1000, 0x1000, 0x2000, 0x1000)
    message = b"retroZ Eden smoke: guest booted"
    struct.pack_into(
        "<6I", rom, 0x80,
        0x10000100,  # adr x0, 0xA0 (message)
        0xD2800001 | (len(message) << 5),  # mov x1, message length
        0xD40004E1,  # svc #0x27 (OutputDebugString)
        0xD2A01F40,  # mov x0, 250 << 16 (about 16 milliseconds in nanoseconds)
        0xD4000161,  # svc #0xB (SleepThread)
        0x17FFFFFE,  # b 0x8c (sleep again)
    )
    rom[0xA0:0xA0 + len(message)] = message
    return bytes(rom)


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip(), file=sys.stderr)
        sys.exit(2)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, data in (("loop.sfc", snes()), ("loop.nes", nes()), ("loop.gb", gb()),
                       ("loop.gba", gba()), ("loop.nds", nds()), ("loop.dol", gamecube()),
                       ("wii-loop.elf", wii()), ("loop.nro", switch())):
        (out / name).write_bytes(data)


if __name__ == "__main__":
    main()
