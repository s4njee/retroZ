#!/usr/bin/env python3
"""Write tiny test ROMs that only loop forever, for checking that cores load and run.

Usage:
    python3 tools/make-test-roms.py OUTPUT_DIR [--dolphin-timing-switch]

Writes loop.sfc (SNES LoROM), loop.nes (iNES, mapper 0), loop.gb (Game Boy), loop.gba,
loop.nds (Nintendo DS), loop.z64 (Nintendo 64), loop.dol (GameCube), wii-loop.elf (Wii), psp-loop.elf (PSP),
loop.nro (Switch), and loops for Genesis, Master System, Game Gear, Sega CD, 32X, PC Engine,
SuperGrafx, Neo Geo Pocket, WonderSwan, Virtual Boy, Atari 2600, Atari 7800 and Lynx.
The CD images and SNES add-on cartridges pair with original test boot ROMs in their
own system folders. The Saturn playlist and Dreamcast GDI are original test discs.
The DS ROM has the logo's fixed checksum but no Nintendo logo; melonDS DS boots it directly.
The GameCube and Wii programs count in RAM at 0x80400000. With --dolphin-timing-switch,
they switch the video interface clock to 54 MHz and back to 27 MHz. The NRO prints a boot marker
using OutputDebugString. All are written
from scratch for retroZ's packaging tests and contain no third-party code or data.
"""

import struct
import sys
from pathlib import Path


def snes(single_bank=False):
    rom = bytearray((32 if single_bank else 64) * 1024)
    rom[0:2] = b"\x80\xfe"  # $8000: BRA -2
    header = 0x7FC0
    rom[header:header + 21] = b"RETROZ LOOP TEST".ljust(21)
    rom[header + 0x15] = 0x20  # LoROM, slow
    rom[header + 0x16] = 0x00  # ROM only
    rom[header + 0x17] = 0x05 if single_bank else 0x06  # 32 or 64 KiB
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


def n3ds():
    """An original ARM loop in a 3DSX homebrew container."""
    code = struct.pack("<4I", 0xE3A00000, 0xE3A01001, 0xE2800001, 0xEAFFFFFD)
    header = struct.pack("<4sHHIIIIII", b"3DSX", 32, 8, 0, 0, len(code), 4, 4, 0)
    return header + bytes(24) + code + bytes(8)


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


def pc_engine(cd=False):
    """HuC6280 program that records two pad scans, a RAM bank, and a battery byte."""
    rom = bytearray(8 * 1024)
    code = bytearray.fromhex("78 D8 D4 A2 FF 9A")  # SEI, CLD, CSH, LDX #$FF, TXS
    code += bytes.fromhex("A9 FF 53 01 A9 F8 53 02")  # MPR0 = I/O, MPR1 = work RAM

    def store(address, value):
        code.extend(bytes((0xA9, value, 0x8D)) + struct.pack("<H", address))

    # Write a color for the backdrop without enabling sprites or tile layers.
    for palette in (0, 0x100):
        store(0x0402, palette & 0xFF)
        store(0x0403, palette >> 8)
        store(0x0404, 0xC0 if cd else 0x38)
        store(0x0405, 0)
    code += bytes.fromhex("A9 F9 53 04")  # MPR2: a distinct second WRAM bank on SuperGrafx
    store(0x4000, 0x67)
    code += bytes.fromhex("A9 F7 53 04")  # MPR2 = battery RAM
    if cd:
        store(0x1807, 0x80)  # enable CD backup RAM
    code += bytes.fromhex("AD 08 40 C9 A5 F0 05")  # preserve a previously saved marker
    store(0x4008, 0x5A)
    code += bytes.fromhex("AD 08 40 8D 42 20")  # copy the battery byte to WRAM
    code += bytes.fromhex("AD 00 10 29 80 8D 40 20")  # bit 7 is clear with a CD unit
    store(0x2041, 0x43 if cd else 0x48)

    loop = 0xE000 + len(code)
    # CLR resets the multitap counter; lowering it while SEL stays high switches banks
    # on a six-button pad. Record all five slots, first III–VI and then I, II, Select, Run.
    for bank in (0x2015, 0x2010):
        store(0x1000, 3)
        store(0x1000, 1)
        for port in range(5):
            store(0x1000, 0)
            code += bytes.fromhex("AD 00 10 29 0F 8D") + struct.pack("<H", bank + port)
            store(0x1000, 1)
    code += bytes.fromhex("EE 20 20")  # INC $2020, exercised by save/restore
    code += bytes((0x4C,)) + struct.pack("<H", loop)
    rom[:len(code)] = code
    struct.pack_into("<H", rom, 0x1FFE, 0xE000)
    return bytes(rom)


def pc_engine_cd():
    disc = bytearray(32 * 2048)
    disc[:15] = b"retroZ CD probe"
    return bytes(disc)


def ngp(color):
    rom = bytearray(128 * 1024)
    struct.pack_into("<I", rom, 0x1C, 0x200040)
    rom[0x23] = 0x10 if color else 0
    rom[0x24:0x30] = b"RETROZ LOOP "
    # LD ($4000), $5A; JP $200045
    rom[0x40:0x49] = bytes.fromhex("f1 00 40 00 5a 1b 45 00 20")
    return rom


def wonderswan(color, portrait=False):
    rom = bytearray(64 * 1024)
    # V30 starts at FFFF:0000. Set DS to zero, write a marker to work RAM,
    # and continually record the X and Y cursor ports.
    program = bytes.fromhex(
        "31 c0 8e d8 c6 06 00 10 5a"
        "b0 20 e6 b5 e4 b5 a2 01 10"
        "b0 10 e6 b5 e4 b5 a2 02 10 eb ec"
    )
    rom[:len(program)] = program
    rom[-16:-11] = bytes.fromhex("ea 00 00 00 f0")  # JMP FAR F000:0000
    rom[-9] = color
    rom[-5] = 1  # 8 KiB battery RAM
    rom[-4] = portrait
    struct.pack_into("<H", rom, len(rom) - 2, sum(rom) & 0xffff)
    return rom


def virtual_boy():
    rom = bytearray(64 * 1024)
    # V810 reset at $FFFFFFF0. Write a marker to work RAM at $05001000, then branch to self.
    struct.pack_into("<7H", rom, len(rom) - 16, 0xBC20, 0x0500,
                     0xA040, 0x005A, 0xD041, 0x1000, 0x8A00)
    return rom


def atari2600():
    rom = bytearray(4096)
    # Build a 262-line NTSC frame using TIA VSYNC and WSYNC, and set a background color.
    program = bytes.fromhex(
        "78 d8 a2 ff 9a a9 5a 85 80"
        "a9 02 85 00 85 02 85 02 85 02"
        "a9 00 85 00 85 01 a9 46 85 09"
        "a2 00 85 02 ca d0 fb"
        "85 02 85 02 85 02 4c 09 f0"
    )
    rom[:len(program)] = program
    struct.pack_into("<HH", rom, len(rom) - 4, 0xf000, 0xf000)
    return rom


def atari7800():
    rom = bytearray(32 * 1024)
    program = bytes.fromhex("78 d8 a9 16 85 01 a9 5a 8d 00 18 4c 0b 80")
    rom[:len(program)] = program
    struct.pack_into("<HHH", rom, len(rom) - 6, 0x8000, 0x8000, 0x8000)
    header = bytearray(128)
    header[:10] = b"\x01ATARI7800"
    header[17:28] = b"RETROZ LOOP"
    struct.pack_into(">I", header, 49, len(rom))
    header[55:57] = b"\x01\x01"
    header[100:] = b"ACTUAL CART DATA STARTS HERE"
    return header + rom


def lynx_homebrew():
    # The Handy core recognizes the BS93 RAM homebrew format by its header.
    # A short 65C02 program records the joystick register in work RAM.
    program = bytes.fromhex("a9 5a 8d 00 10 ad b0 fc 8d 01 10 80 f8")
    return b"\x80\x08" + struct.pack(">HH", 0x020a, 10 + len(program)) + b"BS93" + program




def sufami_cart(marker):
    rom = bytearray(512 * 1024)
    rom[:14] = b"BANDAI SFC-ADX"
    rom[0x80] = marker
    return rom


def sufami_bios():
    # An original 65C816 probe reads both cartridge slots into work RAM.
    rom = bytearray(snes() * 8)
    rom[:14] = b"BANDAI SFC-ADX"
    rom[16:30] = b"SFC-ADX BACKUP"
    rom[0x100:0x117] = bytes.fromhex(
        "a9 5a 8d 00 01 af 80 80 20 8d 01 01 af 80 80 40 8d 02 01 80 fe"
    ).ljust(23, b"\0")
    rom[0x7FC0:0x7FD5] = b"ADD-ON BASE CASSETE".ljust(21)
    struct.pack_into("<H", rom, 0x7FFC, 0x8100)
    return rom


def bsx_cart():
    rom = bytearray(snes() * 16)
    header = 0x7FC0
    rom[header + 21:header + 27] = bytes([0x80, 0xFF, 0xFF, 0x20, 0, 0x33])
    return rom


def bsx_bios():
    rom = bytearray(snes() * 32)
    header = 0x7FC0
    rom[header - 14] = 0x5A
    rom[header:header + 21] = b"Satellaview BS-X".ljust(21)
    rom[header + 24] = 5  # 32 KiB save RAM
    rom[header + 26] = 0x33
    rom[:7] = bytes.fromhex("a9 5a 8d 00 01 80 fe")
    return rom


def sgb_bios():
    rom = bytearray(snes())
    header = 0x7FC0
    # Title and coprocessor type identify the SGB board. The program is an original loop.
    rom[header:header + 21] = b"Super GAMEBOY".ljust(21)
    rom[header + 22] = 0xe3
    rom[header + 23] = 5
    return rom


def sgb_cart():
    rom = bytearray(gb())
    rom[0x146:0x14A] = bytes([3, 3, 0, 2])  # SGB-enhanced, MBC1 with 8 KiB battery RAM
    rom[0x14D] = (-sum(rom[0x134:0x14D]) - 25) & 0xFF
    return rom


def n64():
    rom = bytearray(1024 * 1024)
    struct.pack_into(">IIII", rom, 0, 0x80371240, 0x0F, 0x80000400, 0)
    rom[0x20:0x34] = b"RETROZ LOOP TEST".ljust(20)
    rom[0x3B:0x3F] = b"NZTE"
    # Mupen64Plus's high-level PIF boot copies this original code to RSP DMEM.
    program = [0x3C09A440]  # lui t1, $a440 (VI registers)
    for offset, value in ((0x18, 525), (0x0C, 2), (0x08, 320), (0x04, 0x1000),
                          (0x24, 0x006C02EC), (0x28, 0x002501FF), (0x30, 0x200),
                          (0x34, 0x400), (0x00, 0x3002)):
        program.extend((0x3C0A0000 | (value >> 16), 0x354A0000 | (value & 0xFFFF),
                        0xAD2A0000 | offset))  # write the VI timing and framebuffer settings
    program.extend((0x1000FFFF, 0x25080001))  # branch to self; addiu t0, t0, 1
    struct.pack_into(f">{len(program)}I", rom, 0x40, *program)
    return rom


def saturn_fixtures(out):
    bios = out / "saturn-system"
    bios.mkdir(exist_ok=True)
    firmware = bytearray(512 * 1024)
    struct.pack_into(">4I", firmware, 0, 0x200, 0x060FFF00, 0x200, 0x060FFF00)
    # An SH-2 reset program that writes to the two backup devices and loops.
    struct.pack_into(">8H2I", firmware, 0x200,
                     0xD003, 0xE15A, 0x2010, 0xD103, 0xE05B, 0x2100, 0xAFFE, 0x0009,
                     0x00180201, 0x04000201)
    for name in ("mpr-17933.bin", "sega_101.bin", "saturn_bios.bin"):
        (bios / name).write_bytes(firmware)
    for label in ("a", "b"):
        disc = bytearray(2048 * 300)
        disc[:16] = b"SEGA SEGASATURN "
        disc[0x20:0x2A] = f"RZ-TEST-{label}".ljust(10).encode("ascii")
        disc[0x30:0x34] = b"CD-1"
        disc[0x40:0x4A] = b"U         "
        disc[0x60:0x70] = b"RETROZ LOOP TEST"
        (out / f"saturn-{label}.bin").write_bytes(disc)
        (out / f"saturn-{label}.cue").write_text(
            f'FILE "saturn-{label}.bin" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n',
            encoding="ascii")
    (out / "saturn.m3u").write_text("saturn-a.cue\nsaturn-b.cue\n", encoding="ascii")


def dreamcast_fixtures(out):
    block = 2048
    session_lba = 45000
    directory_sector = 20
    executable_sector = 21

    def record(name, sector, flags):
        entry = bytearray(33 + len(name) + (len(name) % 2 == 0))
        entry[0] = len(entry)
        struct.pack_into("<I", entry, 2, session_lba + sector)
        struct.pack_into(">I", entry, 6, session_lba + sector)
        struct.pack_into("<I", entry, 10, block)
        struct.pack_into(">I", entry, 14, block)
        entry[18:25] = bytes((126, 1, 1, 0, 0, 0, 0))
        entry[25] = flags
        entry[28:32] = b"\x01\0\0\x01"
        entry[32] = len(name)
        entry[33:33 + len(name)] = name
        return entry

    area = bytearray((executable_sector + 1) * block)
    fields = {0: b"SEGA SEGAKATANA ", 0x10: b"SEGA ENTERPRISES", 0x20: b"0000 GD-ROM1/1  ",
              0x30: b"JUE     ", 0x38: b"0000000 ", 0x40: b"RZ-TEST   ", 0x4A: b"V1.000",
              0x50: b"20260101", 0x60: b"LOOP.BIN        ", 0x80: b"RETROZ LOOP TEST"}
    for offset, text in fields.items():
        area[offset:offset + len(text)] = text
    # The original IP bootstrap jumps to the program loaded at $8c010000 by the HLE BIOS.
    struct.pack_into("<4HI", area, 0x300, 0xD001, 0x402B, 0x0009, 0x0009, 0x8C010000)
    descriptor = 16 * block
    area[descriptor:descriptor + 7] = b"\x01CD001\x01"
    area[descriptor + 40:descriptor + 72] = b"RETROZ TEST".ljust(32)
    volume_blocks = session_lba + len(area) // block
    struct.pack_into("<I", area, descriptor + 80, volume_blocks)
    struct.pack_into(">I", area, descriptor + 84, volume_blocks)
    area[descriptor + 120:descriptor + 132] = b"\x01\0\0\x01\x01\0\0\x01\0\x08\x08\0"
    root = record(b"\0", directory_sector, 2)
    area[descriptor + 156:descriptor + 156 + len(root)] = root
    area[17 * block:17 * block + 7] = b"\xffCD001\x01"
    entries = root + record(b"\x01", directory_sector, 2) + record(b"LOOP.BIN;1", executable_sector, 0)
    area[directory_sector * block:directory_sector * block + len(entries)] = entries
    struct.pack_into("<2H", area, executable_sector * block, 0xAFFE, 0x0009)

    (out / "dc-track01.bin").write_bytes(bytes(450 * block))
    (out / "dc-track02.raw").write_bytes(bytes(100 * 2352))
    (out / "dc-track03.bin").write_bytes(area)
    (out / "dreamcast.gdi").write_text(
        "3\n1 0 4 2048 dc-track01.bin 0\n2 450 0 2352 dc-track02.raw 0\n"
        "3 45000 4 2048 dc-track03.bin 0\n", encoding="ascii")


def main():
    timing_switch = sys.argv[2:] == ["--dolphin-timing-switch"]
    if len(sys.argv) != 2 and not timing_switch:
        print(__doc__.strip(), file=sys.stderr)
        sys.exit(2)
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    saturn_fixtures(out)
    dreamcast_fixtures(out)
    for name, data in (("loop.sfc", snes()), ("32k-lorom.sfc", snes(single_bank=True)),
                       ("loop.nes", nes()), ("loop.gb", gb()),
                       ("loop.gba", gba()), ("loop.nds", nds()), ("loop.z64", n64()),
                       ("loop.3dsx", n3ds()),
                       ("loop.md", sega16()), ("loop.sms", sega8(False)),
                       ("loop.gg", sega8(True)), ("loop.32x", sega16(b"SEGA 32X", mars=True)),
                       ("sega-cd.iso", sega_cd()), ("loop.pce", pc_engine()),
                       ("loop.sgx", pc_engine()), ("pce-cd.iso", pc_engine_cd()),
                       ("loop.ngp", ngp(False)), ("loop.ngc", ngp(True)),
                       ("loop.ws", wonderswan(False)), ("loop.wsc", wonderswan(True, portrait=True)),
                       ("loop.vb", virtual_boy()), ("loop.a26", atari2600()),
                       ("loop.a78", atari7800()), ("loop.lnx", lynx_homebrew()),
                       ("sufami-a.st", sufami_cart(0xa1)), ("sufami-b.st", sufami_cart(0xb2)),
                       ("loop.bs", bsx_cart()), ("loop-alone.bs", snes()), ("sgb-loop.gb", sgb_cart()),
                       ("loop.dol", gamecube(timing_switch)), ("wii-loop.elf", wii(timing_switch)),
                       ("psp-loop.elf", psp()), ("loop.nro", switch())):
        (out / name).write_bytes(data)
    test_bios = out / "sega-cd-system"
    test_bios.mkdir(exist_ok=True)
    (test_bios / "bios_CD_U.bin").write_bytes(sega16(b"SEGA MEGA CD", battery=False))
    (out / "sega-cd.cue").write_text(
        'FILE "sega-cd.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n',
        encoding="ascii")
    snes_bios = out / "snes-addon-system"
    snes_bios.mkdir(exist_ok=True)
    (snes_bios / "STBIOS.bin").write_bytes(sufami_bios())
    (snes_bios / "BS-X.bin").write_bytes(bsx_bios())
    (snes_bios / "SGB1.sfc").write_bytes(sgb_bios())
    pce_bios = out / "pce-cd-system"
    pce_bios.mkdir(exist_ok=True)
    (pce_bios / "syscard3.pce").write_bytes(pc_engine(cd=True))
    (out / "pce-cd.cue").write_text(
        'FILE "pce-cd.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n',
        encoding="ascii")


if __name__ == "__main__":
    main()
