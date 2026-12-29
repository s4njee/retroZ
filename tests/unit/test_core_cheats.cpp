// Cheats against the real bundled cores (Q1 / SQ1.3).
//
// Runs only when RETROZ_CORES_DIR names a folder with the cores, as the packaging build does
// after tools/fetch-cores.py:
//
//   RETROZ_CORES_DIR=out/cores retroz_tests -tc='bundled cores*'
//
// Each system gets a tiny ROM, written here, that loops forever copying bytes, so that the
// test sees what the game itself reads:
//
//   A  <- a ROM byte (0x11)   a Game Genie code that patches the ROM byte shows up in A
//   B' <- B, B2' <- B2        a RAM-write code (PAR, GameShark, CodeBreaker, Mesen's AAAA:VV)
//                             for B or B2 shows up in B' / B2'
//   D  <- C                   a retroZ RAM cheat on C shows up in D
//
// The DS has no Game Genie; its ROM's code runs from RAM. PlayStation and N64 need a BIOS or
// boot code that can't be written here; docs/cheats.md has their manual checklist.
#include "DiscFixture.h"
#include "TestUtil.h"
#include "emu/CheatCodes.h"
#include "emu/Cheats.h"
#include "emu/Rewind.h"
#include "emu/Session.h"
#include "util/File.h"

#include <doctest.h>

#include <SDL3/SDL_stdinc.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <format>
#include <string>
#include <vector>

namespace emu = retroz::emu;
namespace fs = std::filesystem;
using retroz::systems::SystemId;
using retroz::test::TempDir;

namespace {

// --- Game Genie encoders (the cores decode; these are the inverse of their decoders) ------

// SNES: snes9x's S9xGameGenieToRaw swaps the hex digits through "DF4709156BC8A23E", then
// shuffles the address bits. Here the shuffle is run backwards bit by bit.
std::uint32_t snesShuffle(std::uint32_t a) {
    return ((a & 0x003C00u) << 10) + ((a & 0x00003Cu) << 14) + ((a & 0xF00000u) >> 8) +
           ((a & 0x000003u) << 10) + ((a & 0x00C000u) >> 6) + ((a & 0x0F0000u) >> 12) +
           ((a & 0x0003C0u) >> 6);
}

std::string snesGameGenie(std::uint32_t address, std::uint8_t value) {
    std::uint32_t raw = 0;
    for (unsigned bit = 0; bit < 24; ++bit) {
        if (address & snesShuffle(1u << bit)) raw |= 1u << bit;
    }
    const std::string hex = std::format("{:02X}{:06X}", value, raw);
    constexpr std::string_view kReal = "0123456789ABCDEF", kGenie = "DF4709156BC8A23E";
    std::string out;
    for (std::size_t i = 0; i < hex.size(); ++i) {
        if (i == 4) out += '-';
        out += kGenie[kReal.find(hex[i])];
    }
    return out;
}

// NES: the six-letter code (nesdev wiki "Game Genie").
std::string nesGameGenie(std::uint16_t address, std::uint8_t value) {
    const unsigned a = address, d = value;
    const std::array<unsigned, 6> n{
        (d & 7u) | ((d >> 4u) & 8u),  (d >> 4u & 7u) | (a >> 4u & 8u), (a >> 4u) & 7u,
        ((a >> 12u) & 7u) | (a & 8u), (a & 7u) | ((a >> 8u) & 8u),     ((a >> 8u) & 7u) | (d & 8u),
    };
    constexpr std::string_view kLetters = "APZLGITYEOXUKSVN";
    std::string out;
    for (const unsigned x : n) out += kLetters[x];
    return out;
}

// Game Boy: "ABC-DEF": AB the value, address = F^F . C . D . E (gambatte's setGameGenie).
std::string gbGameGenie(std::uint16_t address, std::uint8_t value) {
    return std::format("{:02X}{:X}-{:X}{:X}{:X}", value, (address >> 8u) & 0xFu,
                       (address >> 4u) & 0xFu, address & 0xFu, ((address >> 12u) & 0xFu) ^ 0xFu);
}

// --- Test ROMs ----------------------------------------------------------------------------

std::vector<std::uint8_t> snesRom() {
    std::vector<std::uint8_t> rom(32 * 1024);
    // $8000 (emulation mode, data bank 0, so $00xx is WRAM $7E00xx):
    const std::vector<std::uint8_t> code{
        0xAD, 0x00, 0x81, 0x8D, 0x10, 0x00, // LDA $8100 : STA $0010   A  <- ROM
        0xAD, 0x20, 0x00, 0x8D, 0x21, 0x00, // LDA $0020 : STA $0021   D  <- C
        0xAD, 0x30, 0x00, 0x8D, 0x31, 0x00, // LDA $0030 : STA $0031   B' <- B
        0xAD, 0x32, 0x00, 0x8D, 0x33, 0x00, // LDA $0032 : STA $0033   B2'<- B2
        0x80, 0xE6,                         // BRA $8000
    };
    std::ranges::copy(code, rom.begin());
    rom[0x100] = 0x11; // $8100
    const std::string_view title = "RETROZ CHEAT TEST    ";
    std::ranges::copy(title, rom.begin() + 0x7FC0);
    rom[0x7FD5] = 0x20; // LoROM
    rom[0x7FD7] = 0x08;
    rom[0x7FD9] = 0x01;
    rom[0x7FFC] = 0x00; // RESET $8000
    rom[0x7FFD] = 0x80;
    return rom;
}

std::vector<std::uint8_t> nesRom() {
    // Mapper 0 with battery-backed work RAM at $6000.
    std::vector<std::uint8_t> rom{'N', 'E', 'S', 0x1A, 1, 1, 0x02, 0};
    rom.resize(16);
    std::vector<std::uint8_t> prg(16 * 1024);
    const std::vector<std::uint8_t> code{
        0xAD, 0x00, 0xC1, 0x85, 0x10, // LDA $C100 : STA $10      A  <- ROM
        0xAD, 0x10, 0x60, 0x85, 0x21, // LDA $6010 : STA $21      D  <- C (cartridge RAM)
        0xA5, 0x30, 0x85, 0x31,       // LDA $30 : STA $31        B' <- B
        0xA5, 0x32, 0x85, 0x33,       // LDA $32 : STA $33        B2'<- B2
        0x4C, 0x00, 0xC0,             // JMP $C000
    };
    std::ranges::copy(code, prg.begin());
    prg[0x100] = 0x11; // $C100
    for (const std::size_t vector : {0x3FFAu, 0x3FFCu, 0x3FFEu}) {
        prg[vector] = 0x00;
        prg[vector + 1] = 0xC0;
    }
    rom.insert(rom.end(), prg.begin(), prg.end());
    rom.resize(rom.size() + 8 * 1024); // CHR
    return rom;
}

std::vector<std::uint8_t> gbRom() {
    std::vector<std::uint8_t> rom(32 * 1024);
    const std::array<std::uint8_t, 4> entry{0x00, 0xC3, 0x50, 0x01}; // NOP : JP $0150
    std::ranges::copy(entry, rom.begin() + 0x100);
    const std::string_view title = "RZCHEATTEST";
    std::ranges::copy(title, rom.begin() + 0x134);
    int sum = 0;
    for (std::size_t i = 0x134; i < 0x14D; ++i) sum += rom[i];
    rom[0x14D] = static_cast<std::uint8_t>((-sum - 25) & 0xFF);
    rom[0x40] = 0xD9; // the VBlank handler: RETI
    // GameShark codes take effect in the VBlank interrupt, as on the real device: enable it.
    const std::vector<std::uint8_t> code{
        0x3E, 0x01, 0xE0, 0xFF, 0xFB,       // LD A,1 : LDH (IE),A : EI
        0xFA, 0x00, 0x02, 0xEA, 0x10, 0xC0, // LD A,($0200) : LD ($C010),A   A  <- ROM
        0xFA, 0x20, 0xC0, 0xEA, 0x21, 0xC0, // LD A,($C020) : LD ($C021),A   D  <- C
        0xFA, 0x30, 0xC0, 0xEA, 0x31, 0xC0, // LD A,($C030) : LD ($C031),A   B' <- B
        0xFA, 0x32, 0xC0, 0xEA, 0x33, 0xC0, // LD A,($C032) : LD ($C033),A   B2'<- B2
        0xC3, 0x55, 0x01,                   // JP $0155
    };
    std::ranges::copy(code, rom.begin() + 0x150);
    rom[0x200] = 0x11;
    return rom;
}

std::vector<std::uint8_t> gbaRom() {
    // Bigger than EWRAM: mGBA runs smaller files as multiboot images, from RAM.
    std::vector<std::uint8_t> rom(512 * 1024);
    const auto put = [&](std::size_t at, std::uint32_t word) {
        for (unsigned b = 0; b < 4; ++b) rom[at + b] = static_cast<std::uint8_t>(word >> (8u * b));
    };
    put(0x00, 0xEA00002E); // B 0x080000C0
    const std::string_view title = "RZCHEATTEST";
    std::ranges::copy(title, rom.begin() + 0xA0);
    rom[0xB2] = 0x96;
    int sum = 0;
    for (std::size_t i = 0xA0; i < 0xBD; ++i) sum += rom[i];
    rom[0xBD] = static_cast<std::uint8_t>((-sum - 0x19) & 0xFF);
    // 0xC0: load eight addresses from the literal pool at 0x140, then copy bytes forever.
    const std::array<std::uint32_t, 8> pool{
        0x08000200, 0x02000010, // ROM byte -> A (EWRAM)
        0x03000020, 0x02000021, // C (IWRAM) -> D
        0x02000030, 0x02000031, // B -> B'
        0x03000032, 0x03000033, // B2 (IWRAM) -> B2'
    };
    std::size_t pc = 0xC0;
    for (unsigned r = 0; r < 8; ++r, pc += 4) // LDR r, [PC, #off]
        put(pc, 0xE59F0000u | (r << 12u) | static_cast<std::uint32_t>(0x140 + 4 * r - (pc + 8)));
    const std::size_t loop = pc;
    for (unsigned r = 0; r < 8; r += 2) {
        put(pc, 0xE5D08000u | (r << 16u));           // LDRB r8, [r]
        put(pc + 4, 0xE5C08000u | ((r + 1) << 16u)); // STRB r8, [r+1]
        pc += 8;
    }
    put(pc, 0xEA000000u | (static_cast<std::uint32_t>(
                               (static_cast<long>(loop) - static_cast<long>(pc + 8)) / 4) &
                           0xFFFFFFu));
    for (unsigned i = 0; i < 8; ++i) put(0x140 + 4 * i, pool[i]);
    rom[0x200] = 0x11;
    return rom;
}

// Nintendo DS: the ARM9 runs from main RAM (loaded from the cartridge at boot); the ARM7 waits
// for VBlank interrupts.
// The "ROM byte" is in the ARM9's own image, now in RAM, so there's no Game Genie check.
std::vector<std::uint8_t> ndsRom() {
    std::vector<std::uint8_t> rom(128 * 1024);
    const auto put = [&](std::size_t at, std::uint32_t word) {
        for (unsigned b = 0; b < 4; ++b) rom[at + b] = static_cast<std::uint8_t>(word >> (8u * b));
    };
    const std::string_view title = "RZCHEATTEST";
    std::ranges::copy(title, rom.begin());
    // ARM9: 0x200 bytes from 0x200 to 0x02000000; ARM7: 0x100 bytes from 0x400 to 0x02380000.
    // Both before 0x4000, as homebrew has them.
    put(0x20, 0x200);
    put(0x24, 0x02000000);
    put(0x28, 0x02000000);
    put(0x2C, 0x200);
    put(0x30, 0x400);
    put(0x34, 0x02380000);
    put(0x38, 0x02380000);
    put(0x3C, 0x100);
    put(0x80, static_cast<std::uint32_t>(rom.size()));
    put(0x84, 0x4000);
    // The ARM7 takes the VBlank interrupt, as every game's does: melonDS runs Action Replay
    // codes there, as the real cartridge did by hooking the ARM7's VBlank handler.
    const std::size_t arm7 = 0x400;
    const auto ldr = [&](std::size_t at, unsigned rd, unsigned pool) { // LDR rd, [PC, #...]
        put(arm7 + at,
            0xE59F0000u | (rd << 12u) | static_cast<std::uint32_t>(0x80 + 4 * pool - (at + 8)));
    };
    ldr(0x00, 0, 0);              // r0 = the IRQ handler's address slot
    ldr(0x04, 1, 1);              // r1 = handler
    put(arm7 + 0x08, 0xE5801000); // STR r1, [r0]
    ldr(0x0C, 0, 2);              // r0 = DISPSTAT
    put(arm7 + 0x10, 0xE3A01008); // MOV r1, #8 (VBlank interrupt on)
    put(arm7 + 0x14, 0xE1C010B0); // STRH r1, [r0]
    ldr(0x18, 0, 3);              // r0 = IE
    put(arm7 + 0x1C, 0xE3A01001); // MOV r1, #1 (VBlank)
    put(arm7 + 0x20, 0xE5801000); // STR r1, [r0]
    ldr(0x24, 0, 4);              // r0 = IME
    put(arm7 + 0x28, 0xE5801000); // STR r1, [r0]
    put(arm7 + 0x2C, 0xE10F0000); // MRS r0, CPSR
    put(arm7 + 0x30, 0xE3C00080); // BIC r0, r0, #0x80 (interrupts on)
    put(arm7 + 0x34, 0xE121F000); // MSR CPSR_c, r0
    put(arm7 + 0x38, 0xEAFFFFFE); // B .
    ldr(0x3C, 0, 5);              // handler: r0 = IF
    put(arm7 + 0x40, 0xE3A01001); // MOV r1, #1
    put(arm7 + 0x44, 0xE5801000); // STR r1, [r0] (acknowledge VBlank)
    put(arm7 + 0x48, 0xE12FFF1E); // BX LR
    const std::array<std::uint32_t, 6> arm7Pool{0x0380FFFC, 0x0238003C, 0x04000004,
                                                0x04000210, 0x04000208, 0x04000214};
    for (unsigned i = 0; i < arm7Pool.size(); ++i) put(arm7 + 0x80 + 4 * i, arm7Pool[i]);
    const std::array<std::uint32_t, 8> pool{
        0x02000100, 0x02100010, // the image's byte -> A
        0x02100020, 0x02100021, // C -> D
        0x02100030, 0x02100031, // B -> B'
        0x02100032, 0x02100033, // B2 -> B2'
    };
    const std::size_t arm9 = 0x200;
    std::size_t pc = 0;
    for (unsigned r = 0; r < 8; ++r, pc += 4)
        put(arm9 + pc,
            0xE59F0000u | (r << 12u) | static_cast<std::uint32_t>(0x140 + 4 * r - (pc + 8)));
    const std::size_t loop = pc;
    for (unsigned r = 0; r < 8; r += 2) {
        put(arm9 + pc, 0xE5D08000u | (r << 16u));
        put(arm9 + pc + 4, 0xE5C08000u | ((r + 1) << 16u));
        pc += 8;
    }
    put(arm9 + pc, 0xEA000000u | (static_cast<std::uint32_t>(
                                      (static_cast<long>(loop) - static_cast<long>(pc + 8)) / 4) &
                                  0xFFFFFFu));
    for (unsigned i = 0; i < 8; ++i) put(arm9 + 0x140 + 4 * i, pool[i]);
    rom[arm9 + 0x100] = 0x11;
    // melonDS DS checks the logo's fixed checksum (not the logo); then the header's CRC-16.
    rom[0x15C] = 0x56;
    rom[0x15D] = 0xCF;
    std::uint32_t crc = 0xFFFF;
    for (std::size_t i = 0; i < 0x15E; ++i) {
        crc ^= rom[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc & 1u) ? (crc >> 1u) ^ 0xA001u : crc >> 1u;
    }
    rom[0x15E] = static_cast<std::uint8_t>(crc);
    rom[0x15F] = static_cast<std::uint8_t>(crc >> 8u);
    return rom;
}

// --- The test -----------------------------------------------------------------------------

struct Case {
    SystemId system;
    std::string core;
    std::string file;
    std::vector<std::uint8_t> rom;
    std::uint32_t a, b, b2, c, d; // the addresses above; B' = B + 1, B2' = B2 + 1
    std::string genie;            // patches the ROM byte to 0x22; empty where there's none
    std::string write;            // writes 0x55 to B
    std::string writeBoth;        // writes 0x66 to B and 0x77 to B2, as one "+"-joined code
};

fs::path findCore(const fs::path& dir, std::string_view name) {
    for (const auto& e : fs::directory_iterator(dir)) {
        if (e.path().filename().string().starts_with(std::string(name) + "_libretro."))
            return e.path();
    }
    return {};
}

void run(emu::Session& s, int frames) {
    for (int i = 0; i < frames; ++i) s.runFrame();
}

} // namespace

TEST_CASE("bundled cores: codes and RAM cheats reach the game on every 2D system") {
    const char* env = SDL_getenv("RETROZ_CORES_DIR"); // MSVC deprecates std::getenv
    if (!env || !*env) {
        MESSAGE("RETROZ_CORES_DIR isn't set; skipped");
        return;
    }
    const std::vector<Case> cases{
        {SystemId::SNES, "snes9x", "cheat.sfc", snesRom(), 0x7E0010, 0x7E0030, 0x7E0032, 0x7E0020,
         0x7E0021, snesGameGenie(0x008100, 0x22), "7E003055", "7E003066+7E003277"},
        {SystemId::NES, "mesen", "cheat.nes", nesRom(), 0x0010, 0x0030, 0x0032, 0x6010, 0x0021,
         nesGameGenie(0xC100, 0x22), "0030:55", "0030:66+0032:77"},
        {SystemId::GB, "gambatte", "cheat.gb", gbRom(), 0xC010, 0xC030, 0xC032, 0xC020, 0xC021,
         gbGameGenie(0x0200, 0x22), "015530C0", "016630C0+017732C0"},
        {SystemId::GBA, "mgba", "cheat.gba", gbaRom(), 0x02000010, 0x02000030, 0x03000032,
         0x03000020, 0x02000021, "", "32000030 0055", "32000030 0066+33000032 0077"},
        {SystemId::NDS, "melondsds", "cheat.nds", ndsRom(), 0x02100010, 0x02100030, 0x02100032,
         0x02100020, 0x02100021, "", "22100030 00000055", "22100030 00000066+22100032 00000077"},
    };
    const fs::path dir = env;
    TempDir tmp;
    for (const auto& t : cases) {
        CAPTURE(t.core);
        const fs::path core = findCore(dir, t.core);
        if (core.empty()) {
            FAIL_CHECK("no " << t.core << " core in " << dir.string());
            continue;
        }
        const fs::path rom = tmp / t.file;
        REQUIRE(retroz::file::writeAtomic(rom, t.rom).empty());
        emu::Session s{{tmp / "saves", tmp / "system", tmp / "tmp"}};
        // melonDS's JIT "fast memory" takes segfaults on purpose and handles them itself; the
        // test framework's crash handler would catch them first.
        s.setOptionOverride("melonds_jit_fast_memory", "disabled");
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(rom, selection).empty());
        REQUIRE(s.load(core, rom, &selection).empty());
        REQUIRE(s.system());
        REQUIRE(s.system()->id == t.system);
        run(s, 10);
        REQUIRE_FALSE(s.cheatMemory().empty());
        // Built afresh for every read, as the app does: a reset may move the core's RAM.
        const auto at = [&](std::uint32_t address) -> int {
            const auto memory = s.cheatMemory();
            const auto offset = memory.offset(address);
            return offset ? memory.byte(*offset) : -1;
        };
        REQUIRE(at(t.a) == 0x11); // the ROM runs

        // Codes go through the same checks and splitting as CHEAT > ADD CODE.
        const auto apply = [&](std::vector<std::string> codes) {
            std::vector<emu::Cheat> cheats;
            for (const auto& c : codes) {
                const auto checked = emu::checkCode(t.system, c);
                REQUIRE_MESSAGE(checked, c << " isn't accepted for " << t.core);
                cheats.push_back({"", checked->code, true});
            }
            s.applyCheats(emu::coreCodes(cheats, emu::corePartsSeparately(t.system)));
            run(s, 10);
        };

        if (!t.genie.empty()) {
            CAPTURE(t.genie);
            apply({t.genie});
            CHECK(at(t.a) == 0x22);
            apply({});
            CHECK(at(t.a) == 0x11); // off again
        }
        apply({t.write});
        CHECK(at(t.b + 1) == 0x55);
        // Codes stay on through GAME > RESET and a savestate load.
        s.reset();
        run(s, 10);
        CHECK(at(t.b + 1) == 0x55);
        std::vector<std::uint8_t> state;
        REQUIRE(s.serializeState(state).empty());
        run(s, 5);
        REQUIRE(s.unserializeState(state, false).empty());
        run(s, 10);
        CHECK(at(t.b + 1) == 0x55);
        apply({t.writeBoth});
        CHECK(at(t.b + 1) == 0x66);
        CHECK(at(t.b2 + 1) == 0x77);
        apply({});

        // retroZ's own RAM cheat, written before each frame as InGame does.
        emu::Cheat ram;
        ram.ram = true;
        ram.address = t.c;
        ram.value = 0x99;
        for (int i = 0; i < 5; ++i) {
            emu::applyRamCheats(s.cheatMemory(), std::span(&ram, 1));
            s.runFrame();
        }
        CHECK(at(t.d) == 0x99);
        s.unload();
    }
}

TEST_CASE("bundled cores: Sega test ROMs exercise cheats, states, rewind and battery saves") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    const char* roms = SDL_getenv("RETROZ_SEGA_TEST_ROMS");
    if (!cores || !*cores || !roms || !*roms) {
        MESSAGE("Set RETROZ_CORES_DIR and RETROZ_SEGA_TEST_ROMS to run with the Sega cores");
        return;
    }
    struct SegaCase {
        SystemId system;
        const char* file;
        const char* genie;
        const char* par;
    };
    using enum SystemId;
    constexpr SegaCase cases[]{
        {Genesis, "loop.md", "EJCA-AEJA", "FF0030:5555"},
        {MasterSystem, "loop.sms", "224-00F-A0E", "00C0-3055"},
        {GameGear, "loop.gg", "224-00F-A0E", "00C0-3055"},
        {Sega32X, "loop.32x", "EJCA-AEJA", "FF0030:5555"},
        {SegaCD, "sega-cd.cue", "", "FF0030:5555"},
    };
    const fs::path fixtures = roms;
    for (const auto& fixture : cases) {
        SUBCASE(fixture.file) {
            TempDir tmp;
            CAPTURE(fixture.file);
            const auto core =
                findCore(cores, fixture.system == Sega32X ? "picodrive" : "genesis_plus_gx");
            REQUIRE_FALSE(core.empty());
            const auto rom = fixtures / fixture.file;
            emu::ContentSelection selection;
            REQUIRE(emu::detectContent(rom, selection).empty());
            REQUIRE(selection.system);
            CHECK(selection.system->id == fixture.system);
            emu::Session session{{tmp / "saves", fixtures / "sega-cd-system", tmp / "tmp"}};
            REQUIRE(session.load(core, rom, &selection).empty());
            const auto base =
                retroz::systems::usesSega16BitPad(fixture.system) ? 0xff0000u : 0xc000u;
            const auto read = [&](std::uint32_t address) -> int {
                const auto memory = session.cheatMemory();
                const auto offset = memory.offset(base + address);
                return offset ? memory.byte(*offset) : -1;
            };
            const auto code = [&](std::string_view text) {
                const auto checked = emu::checkCode(fixture.system, text);
                REQUIRE(checked);
                const emu::Cheat cheat{"", checked->code, true};
                session.applyCheats(
                    emu::coreCodes(std::span(&cheat, 1), emu::corePartsSeparately(fixture.system)));
                run(session, 3);
            };
            run(session, 3);
            if (fixture.system == SegaCD) {
                CHECK(session.cheatMemory().offset(0x80020000));
                CHECK(session.cheatMemory().offset(0x200000));
            }
            if (fixture.system == Sega32X) {
                CHECK(session.cheatMemory().offset(0x06000000));
                session.setPortDevice(0, emu::kSegaPad6);
                CHECK(std::string_view(session.options().get("picodrive_input1")) ==
                      "6 button pad");
                session.setPortDevice(0, emu::kSegaPad3);
                CHECK(std::string_view(session.options().get("picodrive_input1")) ==
                      "3 button pad");
            }
            REQUIRE(read(0x10) == 0x11);
            if (*fixture.genie) {
                code(fixture.genie);
                CHECK(read(0x10) == 0x22);
                session.applyCheats({});
                run(session, 3);
                CHECK(read(0x10) == 0x11);
            }
            code(fixture.par);
            CHECK(read(0x32) == 0x55);
            session.applyCheats({});

            emu::Cheat ram;
            ram.ram = true;
            ram.address = base + 0x20;
            ram.value = 0x99;
            emu::applyRamCheats(session.cheatMemory(), std::span(&ram, 1));
            run(session, 1);
            CHECK(read(0x22) == 0x99);

            std::vector<std::uint8_t> state;
            REQUIRE(session.serializeState(state).empty());
            const auto saved = read(0x24);
            run(session, 3);
            CHECK(read(0x24) != saved);
            REQUIRE(session.unserializeState(state, false).empty());
            CHECK(read(0x24) == saved);

            emu::Rewind rewind;
            rewind.configure(4, 3);
            rewind.frame(session);
            run(session, 1);
            REQUIRE(rewind.rewind(session));
            CHECK(read(0x24) == saved);
            session.unload();

            const auto saves = tmp / "saves" / selection.system->dataSubdirectory();
            if (fixture.system == SegaCD) {
                const auto backup = saves / "scd_U.brm";
                const auto data = retroz::file::readAll(backup);
                REQUIRE(data);
                REQUIRE(data->size() == 0x2000);
                // Change an unused data byte and check it survives a new session.
                auto marked = *data;
                marked[0] = 0xa5;
                REQUIRE(retroz::file::writeAtomic(backup, marked).empty());
                REQUIRE(session.load(core, rom, &selection).empty());
                run(session, 3);
                session.unload();
                CHECK(retroz::file::readAll(backup) == marked);
            } else {
                const auto backup = saves / "loop.srm";
                auto data = retroz::file::readAll(backup);
                REQUIRE(data);
                const auto marker = std::ranges::find(*data, 0x5a);
                REQUIRE(marker != data->end());
                *marker = 0xa5;
                REQUIRE(retroz::file::writeAtomic(backup, *data).empty());
                REQUIRE(session.load(core, rom, &selection).empty());
                run(session, 3);
                CHECK(read(0x40) == 0xa5);
                session.unload();
            }
        }
    }
}

TEST_CASE("bundled cores: PC Engine media, five pads and battery RAM") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    const char* roms = SDL_getenv("RETROZ_PCE_TEST_ROMS");
    if (!cores || !*cores || !roms || !*roms) {
        MESSAGE("Set RETROZ_CORES_DIR and RETROZ_PCE_TEST_ROMS to run with Beetle PCE");
        return;
    }
    const auto core = findCore(cores, "mednafen_pce");
    REQUIRE_FALSE(core.empty());
    const fs::path fixtures = roms;

    struct Pads final : emu::InputSource {
        static constexpr unsigned button(unsigned id) { return 1u << id; }
        std::array<unsigned, 5> pressed{
            button(RETRO_DEVICE_ID_JOYPAD_A) | button(RETRO_DEVICE_ID_JOYPAD_Y),
            button(RETRO_DEVICE_ID_JOYPAD_B) | button(RETRO_DEVICE_ID_JOYPAD_X),
            button(RETRO_DEVICE_ID_JOYPAD_START) | button(RETRO_DEVICE_ID_JOYPAD_L),
            button(RETRO_DEVICE_ID_JOYPAD_SELECT) | button(RETRO_DEVICE_ID_JOYPAD_R),
            button(RETRO_DEVICE_ID_JOYPAD_A) | button(RETRO_DEVICE_ID_JOYPAD_B) |
                button(RETRO_DEVICE_ID_JOYPAD_Y) | button(RETRO_DEVICE_ID_JOYPAD_R),
        };
        void poll() override {}
        std::int16_t state(unsigned port, unsigned device, unsigned index,
                           unsigned id) const override {
            if (port >= pressed.size() || device != RETRO_DEVICE_JOYPAD || index != 0) return 0;
            if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(pressed[port]);
            return id < 16 && (pressed[port] & button(id)) != 0 ? 1 : 0;
        }
    } pads;

    struct Game {
        const char* name;
        SystemId system;
    };
    constexpr Game games[]{
        {"loop.pce", SystemId::PCE},     {"loop.sgx", SystemId::PCE},
        {"pce-cd.cue", SystemId::PCECD}, {"pce-cd.iso", SystemId::PCECD},
        {"pce-cd.chd", SystemId::PCECD},
    };
    for (const auto& game : games) {
        SUBCASE(game.name) {
            TempDir tmp;
            CAPTURE(game.name);
            auto path = fixtures / game.name;
            if (path.extension() == ".chd") {
                const auto sectors = retroz::file::readAll(fixtures / "pce-cd.iso");
                REQUIRE(sectors);
                const auto image = retroz::test::makeChd(
                    retroz::test::frameSectors(*sectors, 0, 2448 - 2048),
                    {"cdzl",
                     2448,
                     4 * 2448,
                     {"TRACK:1 TYPE:MODE1 SUBTYPE:NONE FRAMES:32 PREGAP:0 PGTYPE:MODE1 "
                      "PGSUB:RW POSTGAP:0"}});
                path = tmp / game.name;
                REQUIRE(retroz::file::writeAtomic(path, image).empty());
            }
            emu::ContentSelection selection;
            REQUIRE(emu::detectContent(path, selection).empty());
            REQUIRE(selection.system);
            CHECK(selection.system->id == game.system);
            emu::Session session{{tmp / "save", fixtures / "pce-cd-system", tmp / "work"}};
            session.setOptionOverride("pce_multitap", "enabled");
            for (const int player : {1, 3, 5}) {
                session.setOptionOverride(std::format("pce_default_joypad_type_p{}", player),
                                          "6 Buttons");
            }
            session.setInput(&pads);
            REQUIRE(session.load(core, path, &selection).empty());
            CHECK(session.devicePorts() == 5);
            run(session, 3);

            const auto ram = session.memory(RETRO_MEMORY_SYSTEM_RAM);
            REQUIRE(ram.size() > 0x42);
            CHECK(ram[0x40] == (game.system == SystemId::PCECD ? 0 : 0x80));
            CHECK(ram[0x41] == (game.system == SystemId::PCECD ? 0x43 : 0x48));
            CHECK(ram[0x42] == 0x5A);
            if (path.extension() == ".sgx") {
                REQUIRE(ram.size() > 0x2000);
                CHECK(ram[0x2000] == 0x67);
            }
            constexpr std::array<std::uint8_t, 5> basic{14, 13, 7, 11, 12};
            constexpr std::array<std::uint8_t, 5> extra{14, 13, 11, 11, 6};
            CHECK(std::ranges::equal(ram.subspan(0x10, basic.size()), basic));
            CHECK(std::ranges::equal(ram.subspan(0x15, extra.size()), extra));

            std::vector<std::uint8_t> state;
            REQUIRE(session.serializeState(state).empty());
            ram[0x20] = 0;
            const auto battery = session.memory(RETRO_MEMORY_SAVE_RAM);
            REQUIRE(battery.size() > 8);
            battery[8] = 0xA5;
            REQUIRE(session.unserializeState(state, true).empty());
            CHECK(battery[8] == 0xA5);
            REQUIRE(session.saveSram().empty());
            session.unload();
            REQUIRE(session.load(core, path, &selection).empty());
            run(session, 3);
            CHECK(session.memory(RETRO_MEMORY_SYSTEM_RAM)[0x42] == 0xA5);
        }
    }
}

TEST_CASE("bundled cores: classic handhelds and Atari run original cartridges") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    const char* roms = SDL_getenv("RETROZ_CLASSIC_TEST_ROMS");
    if (!cores || !roms) {
        MESSAGE("Set RETROZ_CORES_DIR and RETROZ_CLASSIC_TEST_ROMS to test the classic cores");
        return;
    }

    struct Pad final : emu::InputSource {
        unsigned pressed = 0;
        void poll() override {}
        std::int16_t state(unsigned port, unsigned device, unsigned index,
                           unsigned id) const override {
            if (port != 0 || device != RETRO_DEVICE_JOYPAD || index != 0) return 0;
            if (id == RETRO_DEVICE_ID_JOYPAD_MASK) return static_cast<std::int16_t>(pressed);
            return id < 16 && (pressed & (1u << id)) != 0 ? 1 : 0;
        }
    } pad;

    using enum SystemId;
    struct Game {
        const char* rom;
        SystemId system;
        std::uint32_t marker, spare;
    };
    constexpr Game fixtures[]{
        {"loop.ngp", NGP, 0x4000, 0x4010},
        {"loop.ngc", NGP, 0x4000, 0x4010},
        {"loop.ws", WonderSwan, 0x1000, 0x1010},
        {"loop.wsc", WonderSwan, 0x1000, 0x1010},
        {"loop.vb", VirtualBoy, 0x05001000, 0x05001010},
        {"loop.a26", Atari2600, 0x80, 0x90},
        {"loop.a78", Atari7800, 0x1800, 0x1810},
        {"loop.lnx", Lynx, 0x1000, 0x1010},
    };

    for (const auto& fixture : fixtures) {
        SUBCASE(fixture.rom) {
            TempDir tmp;
            const auto path = fs::path(roms) / fixture.rom;
            emu::ContentSelection selection;
            REQUIRE(emu::detectContent(path, selection).empty());
            REQUIRE(selection.system);
            CHECK(selection.system->id == fixture.system);
            const auto os = retroz::platform::currentOs();
            const auto core = fs::path(cores) /
                              retroz::systems::coreFileName(selection.system->cores.front(), os);
            emu::Session session{{tmp / "saves", tmp / "system", tmp / "work"}};
            pad.pressed = 1u << RETRO_DEVICE_ID_JOYPAD_UP;
            session.setInput(&pad);
            REQUIRE(session.load(core, path, &selection).empty());
            run(session, 3);
            CHECK(session.frame().width > 0);
            CHECK(session.frame().height > 0);

            auto memory = session.cheatMemory();
            const auto peek = [&](std::uint32_t address) {
                const auto offset = memory.offset(address);
                REQUIRE(offset);
                return memory.read(*offset, 1);
            };
            CHECK(peek(fixture.marker) == 0x5a);
            emu::Cheat cheat;
            cheat.ram = true;
            cheat.address = fixture.spare;
            cheat.value = 0x72;
            emu::applyRamCheats(memory, std::span(&cheat, 1));
            run(session, 1); // Stella applies frontend changes to its RAM on the next frame.
            CHECK(peek(fixture.spare) == 0x72);
            std::vector<std::uint8_t> state;
            REQUIRE(session.serializeState(state).empty());
            cheat.value = 0x34;
            emu::applyRamCheats(memory, std::span(&cheat, 1));
            REQUIRE(session.unserializeState(state, false).empty());
            memory = session.cheatMemory();
            CHECK(peek(fixture.spare) == 0x72);
            emu::Rewind rewind;
            rewind.configure(4, 1);
            rewind.frame(session);
            emu::applyRamCheats(memory, std::span(&cheat, 1));
            run(session, 1);
            REQUIRE(rewind.rewind(session));
            memory = session.cheatMemory();
            CHECK(peek(fixture.spare) == 0x72);

            if (fixture.system == WonderSwan) {
                const bool portrait = path.extension() == ".wsc";
                CHECK(session.rotation() == (portrait ? 1u : 0u));
                CHECK(session.frame().width == (portrait ? 144u : 224u));
                CHECK(session.frame().height == (portrait ? 224u : 144u));
                CHECK(peek(0x1001) == (portrait ? 0x20 : 0x21));
                CHECK(peek(0x1002) == (portrait ? 0x12 : 0x10));
                if (portrait) {
                    session.setOptionOverride("wswan_rotate_display", "landscape");
                } else {
                    pad.pressed |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
                }
                run(session, 3);
                CHECK(session.rotation() == (portrait ? 0u : 1u));
                CHECK(peek(0x1001) == (portrait ? 0x21 : 0x20));
                CHECK(peek(0x1002) == (portrait ? 0x10 : 0x12));
            }
            if (fixture.system == Lynx) {
                CHECK(session.frame().width == 160);
                CHECK(session.frame().height == 102);
                CHECK(peek(0x1001) == 0x80); // Up with Handy's default hardware handedness
                pad.pressed |= 1u << RETRO_DEVICE_ID_JOYPAD_SELECT;
                run(session, 4);
                CHECK(session.frame().width == 102);
                CHECK(session.frame().height == 160);
                const auto direction = peek(0x1001);
                CHECK((direction == 0x10 || direction == 0x20));
            }
            if (fixture.system == VirtualBoy) {
                REQUIRE(session.options().find("vb_3dmode"));
                REQUIRE(session.options().find("vb_anaglyph_preset"));
                REQUIRE(session.options().find("vb_color_mode"));
                CHECK(session.options().set("vb_color_mode", "black & red"));
                CHECK(session.options().set("vb_3dmode", "anaglyph"));
                run(session, 1);
                CHECK(session.frame().width == 384);
            }

            const auto battery = session.memory(RETRO_MEMORY_SAVE_RAM);
            if (fixture.system == WonderSwan || fixture.system == VirtualBoy) {
                REQUIRE(battery.size() > 16);
                battery[16] = 0xa5;
                REQUIRE(session.saveSram().empty());
                session.unload();
                REQUIRE(session.load(core, path, &selection).empty());
                CHECK(session.memory(RETRO_MEMORY_SAVE_RAM)[16] == 0xa5);
            }
        }
    }
}

TEST_CASE("bundled cores: SNES add-ons boot and keep cartridge saves separately") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    const char* roms = SDL_getenv("RETROZ_SNES_ADDON_TEST_ROMS");
    if (!cores || !roms) {
        MESSAGE("Set RETROZ_CORES_DIR and RETROZ_SNES_ADDON_TEST_ROMS to test SNES add-ons");
        return;
    }
    const auto contentDir = fs::path(roms);
    const auto bios = contentDir / "snes-addon-system";
    const auto core = [&](std::string_view name) {
        return fs::path(cores) / retroz::systems::coreFileName(name, retroz::platform::currentOs());
    };
    TempDir tmp;
    emu::Session session{{tmp / "saves", bios, tmp / "work"}};
    SUBCASE("Sufami Turbo") {
        const auto a = contentDir / "sufami-a.st";
        const auto b = contentDir / "sufami-b.st";
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(a, selection).empty());
        const auto engine = core("snes9x");
        const std::array one{a};
        REQUIRE(session.loadSubsystem(engine, "multicart_addon", one, &selection).empty());
        run(session, 3);
        const auto ram = session.memory(RETRO_MEMORY_SYSTEM_RAM);
        REQUIRE(ram.size() > 0x102);
        CHECK(ram[0x100] == 0x5a);
        CHECK(ram[0x101] == 0xa1);
        CHECK(ram[0x102] != 0xb2);
        const auto aRam = session.memory(RETRO_MEMORY_SAVE_RAM);
        REQUIRE(aRam.size() > 0);
        aRam[0] = 0x12;
        session.unload();

        const std::array two{a, b};
        REQUIRE(session.loadSubsystem(engine, "multicart_addon", two, &selection).empty());
        run(session, 3);
        const auto linkedRam = session.memory(RETRO_MEMORY_SYSTEM_RAM);
        REQUIRE(linkedRam.size() > 0x102);
        CHECK(linkedRam[0x101] == 0xa1);
        CHECK(linkedRam[0x102] == 0xb2);
        CHECK(session.memory(RETRO_MEMORY_SAVE_RAM)[0] == 0x12);
        const auto& link = session.subsystems().front();
        REQUIRE(link.roms.size() == 2);
        REQUIRE_FALSE(link.roms[1].memory.empty());
        const auto bRam = session.memory(link.roms[1].memory.front().type);
        REQUIRE(bRam.size() > 0);
        bRam[0] = 0x34;
        session.unload();

        REQUIRE(
            session.loadSubsystem(engine, "multicart_addon", std::array{b}, &selection).empty());
        REQUIRE_FALSE(session.memory(RETRO_MEMORY_SAVE_RAM).empty());
        CHECK(session.memory(RETRO_MEMORY_SAVE_RAM)[0] == 0x34);
    }
    SUBCASE("Satellaview") {
        const auto path = contentDir / "loop.bs";
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(path, selection).empty());
        REQUIRE(session.load(core("snes9x"), path, &selection).empty());
        run(session, 3);
        CHECK(session.frame().width == 256);
        REQUIRE_FALSE(session.memory(RETRO_MEMORY_SAVE_RAM).empty());
        CHECK(session.sramFile().filename() == "loop.srm");
        session.unload();

        session.setDirs({tmp / "saves", tmp / "no-bios", tmp / "work"});
        const auto missing = session.load(core("snes9x"), path, &selection);
        CHECK(missing.find("BS-X.bin") != std::string::npos);
        const auto standalone = contentDir / "loop-alone.bs";
        REQUIRE(emu::detectContent(standalone, selection).empty());
        REQUIRE(session.load(core("snes9x"), standalone, &selection).empty());
        run(session, 3);
        CHECK(session.frame().width == 256);
    }
    SUBCASE("Super Game Boy") {
        const auto path = contentDir / "sgb-loop.gb";
        emu::ContentSelection selection;
        REQUIRE(emu::detectContent(path, selection).empty());
        REQUIRE(selection.system);
        const auto saveDir = tmp / "saves" / selection.system->dataSubdirectory();
        const auto save = saveDir / "sgb-loop.srm";
        const std::vector<std::uint8_t> battery(8192, 0x4b);
        REQUIRE(retroz::file::writeAtomic(save, battery).empty());
        const auto old = fs::file_time_type::clock::now() - std::chrono::hours(1);
        fs::last_write_time(save, old);
        const auto previous = fs::last_write_time(save);
        const std::array paths{path, bios / "SGB1.sfc"};
        REQUIRE(session.loadSubsystem(core("bsnes"), "sgb", paths, &selection).empty());
        run(session, 3);
        CHECK(session.frame().width == 256);
        REQUIRE(session.options().find("bsnes_hide_sgb_border"));
        CHECK(session.options().set("bsnes_hide_sgb_border", "ON"));
        run(session, 3);
        CHECK(session.frame().width == 160);
        CHECK(session.frame().height == 144);
        session.unload();
        CHECK(retroz::file::readAll(save) == battery);
        CHECK(fs::last_write_time(save) != previous);

        fs::last_write_time(save, old);
        const auto beforeReadOnly = fs::last_write_time(save);
        session.setSramWritable(false);
        REQUIRE(session.loadSubsystem(core("bsnes"), "sgb", paths, &selection).empty());
        run(session, 3);
        session.unload();
        CHECK(fs::last_write_time(save) == beforeReadOnly);
        CHECK(retroz::file::readAll(save) == battery);
        CHECK(fs::is_empty(tmp / "work"));
    }
}

TEST_CASE("bundled cores: Beetle Saturn swaps a playlist and preserves both backups") {
    const char* cores = SDL_getenv("RETROZ_CORES_DIR");
    const char* roms = SDL_getenv("RETROZ_SATURN_TEST_ROMS");
    if (!cores || !roms) {
        MESSAGE("Set RETROZ_CORES_DIR and RETROZ_SATURN_TEST_ROMS to test Saturn discs");
        return;
    }
    const auto rom = fs::path(roms) / "saturn.m3u";
    emu::ContentSelection selection;
    REQUIRE(emu::detectContent(rom, selection).empty());
    REQUIRE(selection.system);
    REQUIRE(selection.system->id == retroz::systems::SystemId::Saturn);
    const auto core = fs::path(cores) / retroz::systems::coreFileName(
                                            "mednafen_saturn", retroz::platform::currentOs());
    TempDir temp;
    emu::Session session{{temp / "saves", fs::path(roms) / "saturn-system", temp / "work"}};
    session.loadOptions = [](const retroz::CoreInfo&) {
        return std::map<std::string, std::string>{{"beetle_saturn_cart", "Backup Memory"}};
    };
    REQUIRE(session.load(core, rom, &selection).empty());
    run(session, 4);
    REQUIRE(session.discCount() == 2);
    CHECK(session.discIndex() == 0);
    REQUIRE(session.setTrayOpen(true));
    CHECK(session.trayOpen());
    REQUIRE(session.insertDisc(1));
    REQUIRE(session.setTrayOpen(false));
    CHECK(session.discIndex() == 1);
    CHECK_FALSE(session.trayOpen());
    run(session, 4);
    session.unload();
    const auto saveDir = temp / "saves" / "saturn";
    const auto hasBackup = [&](std::string_view name) {
        std::error_code ec;
        const auto size = fs::file_size(saveDir / name, ec);
        return !ec && size > 0;
    };
    CHECK((hasBackup("saturn.bkr") || hasBackup("saturn.srm")));
    CHECK(hasBackup("saturn.bcr"));
}
