#!/usr/bin/env python3
"""Write tiny test ROMs that only loop forever, for checking that cores load and run.

Usage:
    python3 tools/make-test-roms.py OUTPUT_DIR [--dolphin-timing-switch]

Writes loop.sfc (SNES LoROM), loop.nes (iNES, mapper 0), loop.gb (Game Boy), loop.gba,
loop.nds (Nintendo DS), loop.dol (GameCube), wii-loop.elf (Wii), psp-loop.elf (PSP),
loop.nro (Switch), and loops for Genesis, Master System, Game Gear, Sega CD and 32X.
The Sega CD image pairs with an original test boot ROM under sega-cd-system/.
The DS ROM has the logo's fixed checksum but no Nintendo logo; melonDS DS boots it directly.
The GameCube and Wii programs count in RAM at 0x80400000. With --dolphin-timing-switch,
they switch the video interface clock to 54 MHz and back to 27 MHz. The NRO prints a boot marker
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


def sega16(console=b"SEGA GENESIS", battery=True, mars=False):
    """68000 program with ROM, work RAM and battery RAM probes."""
    rom = bytearray(128 * 1024)
    struct.pack_into(">II", rom, 0, 0xFFFF00, 0x200)
    rom[0x100:0x110] = console.ljust(16)
    rom[0x120:0x150] = b"RETROZ SEGA TEST".ljust(48)
    rom[0x150:0x180] = rom[0x120:0x150]
    rom[0x190] = ord("J")  # standard joypad
    struct.pack_into(">IIII", rom, 0x1A0, 0, len(rom) - 1, 0xFF0000, 0xFFFFFF)
    rom[0x1F0:0x200] = b"U".ljust(16)
    rom[0x400:0x402] = b"\x11\x11"
    program = bytearray()
    if mars:
        # 32X boot header: both SH-2s point to a BRA/NOP loop in cartridge ROM.
        rom[0x3C0:0x3D0] = b"MARS RETROZ TEST"
        struct.pack_into(">IIII", rom, 0x3E0, 0x02000410, 0x02000410, 0x02000000, 0x02000000)
        rom[0x410:0x414] = bytes.fromhex("AFFE 0009")
    if battery:
        rom[0x1B0:0x1BC] = b"RA\xF8\x20" + struct.pack(">II", 0x200000, 0x203FFF)
        program += bytes.fromhex("13FC 0001 00A130F1")  # enable SRAM
        program += bytes.fromhex("0C39 00A5 00200001 6708")  # keep the test's saved marker
        program += bytes.fromhex("13FC 005A 00200001")  # otherwise write a new marker
        program += bytes.fromhex("13F9 00200001 00FF0040")  # copy the marker to work RAM
    # MOVE.W from the first address to the second, with absolute-long operands.
    loop = bytearray()
    for source, dest in ((0x400, 0xFF0010), (0xFF0030, 0xFF0032), (0xFF0020, 0xFF0022)):
        loop += struct.pack(">HII", 0x33F9, source, dest)
    loop += bytes.fromhex("5239 00FF0024")  # ADDQ.B #1,$FF0024
    loop += bytes((0x60, (-len(loop) - 2) & 0xFF))  # BRA to start of loop
    if mars:
        # Run the 68000 loop from WRAM while enabling 32X cartridge mapping.
        program += bytes.fromhex("41F9 00000240 43F9 00FF0100 701F 32D8 51C8 FFFC 4EF9 00FF0100")
        rom[0x200:0x200 + len(program)] = program
        # ADEN on, SH-2s held in reset. The 68000 can now exercise the 32X memory map.
        mars_code = bytes.fromhex("13FC 0001 00A15101")
        # Cartridge ROM is mapped at $880000 with ADEN set.
        program = mars_code + loop.replace(bytes.fromhex("00000400"), bytes.fromhex("00880400"))
        rom[0x240:0x240 + len(program)] = program
    else:
        program += loop
        rom[0x200:0x200 + len(program)] = program
    checksum = sum(word for (word,) in struct.iter_unpack(">H", rom[0x200:])) & 0xFFFF
    struct.pack_into(">H", rom, 0x18E, checksum)
    return bytes(rom)


def sega8(game_gear):
    """Z80 program with ROM, work RAM and battery RAM probes."""
    rom = bytearray(64 * 1024)  # larger than 48 KB so the core uses Sega's mapper
    rom[0:4] = bytes.fromhex("F3 C3 00 02")  # DI; JP $0200
    rom[0x400] = 0x11
    program = bytes.fromhex(
        "3E 08 32 FC FF"        # enable SRAM in the $8000-$BFFF bank
        "3A 00 80 FE A5 28 05"  # keep the test's saved marker
        "3E 5A 32 00 80"        # otherwise write a new marker
        "3A 00 80 32 40 C0"     # copy the marker to work RAM
    )
    loop_at = 0x200 + len(program)
    program += bytes.fromhex(
        "3A 00 04 32 10 C0"     # ROM $0400 -> RAM $C010
        "3A 30 C0 32 32 C0"     # RAM $C030 -> $C032
        "3A 20 C0 32 22 C0"     # RAM $C020 -> $C022
        "21 24 C0 34"           # increment the counter at $C024
    ) + b"\xC3" + struct.pack("<H", loop_at)
    rom[0x200:0x200 + len(program)] = program
    rom[0x7FF0:0x7FF8] = b"TMR SEGA"
    struct.pack_into("<H", rom, 0x7FFA, (sum(rom[:0x7FF0]) + sum(rom[0x8000:])) & 0xFFFF)
    rom[0x7FFF] = 0x6E if game_gear else 0x4E  # export region, 64 KiB
    return bytes(rom)


def sega_cd():
    """A data track with a Sega CD header for use with the test boot ROM."""
    disc = bytearray(32 * 2048)
    disc[:16] = b"SEGADISCSYSTEM  "
    disc[0x100:0x110] = b"SEGA MEGA CD    "
    disc[0x120:0x150] = b"RETROZ CD TEST".ljust(48)
    disc[0x1F0] = ord("U")
    return bytes(disc)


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


def dolphin_loop(timing_switch, wii=False):
    code = b""
    if timing_switch:
        code = struct.pack(
            ">9I",
            0x3C60CC00,  # lis  r3, 0xcc00   (MMIO base)
            0x38800001,  # li   r4, 1
            0xB083206C,  # sth  r4, 0x206c(r3)   (54 MHz video clock)
            0x3CA00200,  # lis  r5, 0x200
            0x7CA903A6,  # mtctr r5
            0x60000000,  # delay: nop
            0x4200FFFC,  #        bdnz delay    (let several video fields elapse)
            0x38800000,  # li   r4, 0
            0xB083206C,  # sth  r4, 0x206c(r3)   (27 MHz video clock)
        )
    # Dolphin only runs cheat codes once the game has a stack: a frame that leads to another,
    # with a return address in it.
    code += struct.pack(
        ">7I",
        0x3C208060,  # lis   r1, 0x8060        r1 = 0x80600000
        0x38810020,  # addi  r4, r1, 0x20
        0x90810000,  # stw   r4, 0(r1)         the frame before it
        0x3CA08000,  # lis   r5, 0x8000
        0x60A54000 if wii else 0x60A53100,  # ori r5, r5, (the program's start)
        0x90A40004,  # stw   r5, 4(r4)
        0x60000000,  # nop
    )
    code += struct.pack(
        ">6I",
        0x3C608040,  # lis   r3, 0x8040        r3 = 0x80400000
        0x38800000,  # li    r4, 0
        0x38840001,  # loop: addi r4, r4, 1
        0x90830000,  #       stw  r4, 0(r3)
        0x4BFFFFF8,  #       b    loop
        0x60000000,  # nop (padding)
    )
    return code.ljust((len(code) + 31) & ~31, b"\0")  # sections are 32-byte aligned


def gamecube(timing_switch=False):
    """A DOL (the GameCube's executable format) that counts in RAM forever."""
    code = dolphin_loop(timing_switch)
    load = 0x80003100  # where homebrew DOLs usually start
    header = bytearray(0x100)
    struct.pack_into(">I", header, 0x00, 0x100)  # text section 0: file offset
    struct.pack_into(">I", header, 0x48, load)  # ...its load address
    struct.pack_into(">I", header, 0x90, len(code))  # ...its size
    struct.pack_into(">I", header, 0xE0, load)  # entry point
    return bytes(header) + code


def wii(timing_switch=False):
    """A big-endian PowerPC ELF that skips a Wii HID4 marker and runs the DOL loop."""
    code = struct.pack(">II", 0x48000008, 0x7C13FBA6) + dolphin_loop(timing_switch, wii=True)
    addr, text_offset, names_offset, section_offset = 0x80004000, 0x100, 0x180, 0x1A0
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


def psp():
    """A PSP ELF that writes a boot marker and sleeps between frames."""
    base, segment, names, sections = 0x08804000, 0x100, 0x300, 0x340
    message = b"retroZ PSP smoke: guest booted\n"
    elf = bytearray(sections + 4 * 40)
    elf[:16] = b"\x7fELF\x01\x01\x01" + bytes(9)
    struct.pack_into("<HHIIIIIHHHHHH", elf, 16, 2, 8, 1, base, 52, sections, 0,
                     52, 32, 1, 40, 4, 3)
    struct.pack_into("<8I", elf, 52, 1, segment, base, segment + 0x80, 0x200, 0x200, 7, 0x100)
    # MIPS entry point. The loader patches the called stubs using the import table.
    code = (
        0x24040001,  # addiu a0, zero, 1 (stdout)
        0x3C050880,  # lui a1, 0x0880
        0x34A54150,  # ori a1, a1, 0x4150 (marker)
        0x24060000 | len(message),  # addiu a2, zero, message length
        0x0C000000 | ((base + 0x40) >> 2), 0,  # jal sceIoWrite; nop
        0x2404411A,  # addiu a0, zero, 16666 (microseconds)
        0x0C000000 | ((base + 0x48) >> 2), 0,  # jal sceKernelDelayThread; nop
        0x1000FFFC, 0,  # b back to the sleep call; nop
    )
    struct.pack_into("<11I", elf, segment, *code)
    struct.pack_into("<4I", elf, segment + 0x40, 0x03E00008, 0, 0x03E00008, 0)
    struct.pack_into("<HH28s5I", elf, segment + 0x80, 0, 0x0100, b"retroZ PSP smoke", 0,
                     0, 0, base + 0xC0, base + 0xE8)
    for entry, lib, nid, stub in (
        (0xC0, 0x100, 0x42EC03AC, 0x40),  # IoFileMgrForUser.sceIoWrite
        (0xD4, 0x120, 0xCEADEB47, 0x48),  # ThreadManForUser.sceKernelDelayThread
    ):
        struct.pack_into("<IHHBBHII", elf, segment + entry, base + lib, 0, 1, 5, 0, 1,
                         base + lib + 0x18, base + stub)
        struct.pack_into("<I", elf, segment + lib + 0x18, nid)
    elf[segment + 0x100:segment + 0x111] = b"IoFileMgrForUser\0"
    elf[segment + 0x120:segment + 0x131] = b"ThreadManForUser\0"
    elf[segment + 0x150:segment + 0x150 + len(message)] = message
    strings = b"\0.text\0.rodata.sceModuleInfo\0.shstrtab\0"
    elf[names:names + len(strings)] = strings
    struct.pack_into("<10I", elf, sections + 40, 1, 1, 6, base, segment, 0x50, 0, 0, 4, 0)
    struct.pack_into("<10I", elf, sections + 80, 7, 1, 2, base + 0x80, segment + 0x80, 52,
                     0, 0, 4, 0)
    struct.pack_into("<10I", elf, sections + 120, strings.index(b".shstrtab"), 3, 0, 0,
                     names, len(strings), 0, 0, 1, 0)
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
    timing_switch = sys.argv[2:] == ["--dolphin-timing-switch"]
    if len(sys.argv) != 2 and not timing_switch:
        print(__doc__.strip(), file=sys.stderr)
        sys.exit(2)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for name, data in (("loop.sfc", snes()), ("loop.nes", nes()), ("loop.gb", gb()),
                       ("loop.gba", gba()), ("loop.nds", nds()),
                       ("loop.md", sega16()), ("loop.sms", sega8(False)),
                       ("loop.gg", sega8(True)), ("loop.32x", sega16(b"SEGA 32X", mars=True)),
                       ("sega-cd.iso", sega_cd()),
                       ("loop.dol", gamecube(timing_switch)), ("wii-loop.elf", wii(timing_switch)),
                       ("psp-loop.elf", psp()), ("loop.nro", switch())):
        (out / name).write_bytes(data)
    test_bios = out / "sega-cd-system"
    test_bios.mkdir(exist_ok=True)
    (test_bios / "bios_CD_U.bin").write_bytes(sega16(b"SEGA MEGA CD", battery=False))
    (out / "sega-cd.cue").write_text(
        'FILE "sega-cd.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n',
        encoding="ascii")


if __name__ == "__main__":
    main()
