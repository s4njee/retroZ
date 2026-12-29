// Isolated processes are required because a libretro core owns process-global callbacks.
#include "TestUtil.h"
#include "emu/Netplay.h"
#include "emu/Session.h"
#include "platform/Platform.h"
#include "util/File.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace emu = retroz::emu;
namespace fs = std::filesystem;
using retroz::test::bytes;
using retroz::test::TempDir;
using namespace std::chrono_literals;

namespace {

constexpr unsigned kFrames = 600;

struct Game {
    explicit Game(const fs::path& dir) : session({dir, dir / "system", dir / "tmp"}) {
        session.setOptionOverride("testcore_netplay_pixels", "enabled");
        session.setSramWritable(false);
    }
    emu::Session session;
};

std::uint16_t buttons(unsigned frame, unsigned slot) {
    return static_cast<std::uint16_t>((frame * (slot + 17) + 117 + slot * 29) & 0xffffu);
}

struct Link {
    struct Pending {
        unsigned due;
        std::vector<std::uint8_t> bytes;
    };
    retroz::platform::UdpPeer front, back;
    std::array<std::deque<Pending>, 2> queues;
    std::array<unsigned, 2> received{};
    unsigned dropped = 0;

    explicit Link(std::uint16_t server) {
        if (const auto error = front.listen(0); !error.empty()) throw std::runtime_error(error);
        if (const auto error = back.join("127.0.0.1", server); !error.empty())
            throw std::runtime_error(error);
    }

    void transfer(unsigned tick) {
        route(tick, 0, front, back);
        route(tick, 1, back, front);
    }

    void route(unsigned tick, unsigned lane, retroz::platform::UdpPeer& source,
               retroz::platform::UdpPeer& dest) {
        std::array<std::uint8_t, 256> packet{};
        while (const auto count = source.receive(packet)) {
            const auto seq = ++received[lane];
            if (seq % 5 == 0 || seq % 11 == 0) {
                ++dropped;
            } else {
                const unsigned lag = 1u + (seq * 7u + lane) % 6u;
                queues[lane].push_back(
                    {tick + lag,
                     {packet.begin(), packet.begin() + static_cast<std::ptrdiff_t>(count)}});
            }
        }
        std::erase_if(queues[lane], [&](const Pending& pending) {
            if (pending.due > tick) return false;
            dest.send(pending.bytes);
            return true;
        });
    }
};

std::string report(const Game& game, const emu::Netplay& connection) {
    return game.session.frameHash() + " " + std::to_string(connection.corrections()) + " " +
           std::to_string(game.session.frameCount());
}

int fail(std::string_view message) {
    std::cerr << message << '\n';
    return 1;
}

int client(const fs::path& work, std::string_view address, bool mismatch) {
    Game game(work / "client");
    const auto rom = work / (mismatch ? "other.rztest" : "online.rztest");
    if (const auto error = game.session.load(RETROZ_TESTCORE_PATH, rom); !error.empty())
        return fail(error);
    emu::Netplay netplay(game.session);
    if (const auto error = netplay.join(address, 3); !error.empty()) return fail(error);
    const auto start = emu::Netplay::Clock::now();
    bool wrote = false;
    for (unsigned tick = 0; tick < 5000; ++tick) {
        netplay.tick(buttons(netplay.position(), 1), netplay.position() < kFrames,
                     start + tick * 16ms);
        if (!netplay.active()) {
            if (mismatch && netplay.status() == "THE GAME CHECKSUM DIFFERS." &&
                game.session.frameCount() == 0)
                return 0;
            return fail(netplay.status());
        }
        if (!wrote && netplay.position() == kFrames && netplay.confirmed() >= kFrames) {
            if (const auto error =
                    retroz::file::writeAtomic(work / "peer.txt", bytes(report(game, netplay)));
                !error.empty())
                return fail(error);
            wrote = true;
        }
        if (wrote && fs::exists(work / "done")) return 0;
        SDL_Delay(1);
    }
    return fail("Netplay client did not finish");
}

struct Process {
    SDL_Process* process;
    ~Process() {
        if (!process) return;
        if (!SDL_WaitProcess(process, false, nullptr)) {
            SDL_KillProcess(process, true);
            SDL_WaitProcess(process, true, nullptr);
        }
        SDL_DestroyProcess(process);
    }
};

int match(const char* executable, bool mismatch) {
    TempDir dir;
    const auto rom = dir / "online.rztest";
    if (!retroz::file::writeAtomic(rom, bytes("retroZ original netplay test")).empty() ||
        !retroz::file::writeAtomic(dir / "other.rztest", bytes("different content")).empty())
        return fail("Could not create test games");
    Game game(dir / "host");
    if (const auto error = game.session.load(RETROZ_TESTCORE_PATH, rom); !error.empty())
        return fail(error);
    emu::Netplay netplay(game.session);
    if (const auto error = netplay.host(0, 2); !error.empty()) return fail(error);
    Link link(netplay.port());
    const auto work = retroz::platform::pathToUtf8(dir.path());
    const auto address = "127.0.0.1:" + std::to_string(link.front.localPort());
    const char* args[]{
        executable, "--client", work.c_str(), address.c_str(), mismatch ? "mismatch" : "match",
        nullptr};
    Process worker{SDL_CreateProcess(args, false)};
    if (!worker.process) return fail(SDL_GetError());

    const auto start = emu::Netplay::Clock::now();
    int result = 1;
    for (unsigned tick = 0; tick < 5000; ++tick) {
        link.transfer(tick);
        netplay.tick(buttons(netplay.position(), 0), netplay.position() < kFrames,
                     start + tick * 16ms);
        if (!netplay.active()) return fail(netplay.status());
        if (mismatch && SDL_WaitProcess(worker.process, false, &result)) {
            return result == 0 && !netplay.connected() && game.session.frameCount() == 0
                       ? 0
                       : fail("Different games got past the handshake");
        }
        if (netplay.position() == kFrames && netplay.confirmed() >= kFrames &&
            fs::exists(dir / "peer.txt"))
            break;
        SDL_Delay(1);
    }
    const auto hostHash = game.session.frameHash();
    const auto hostReport = report(game, netplay);
    if (mismatch || netplay.position() != kFrames || netplay.confirmed() < kFrames ||
        game.session.frameCount() != kFrames || netplay.corrections() == 0 || link.dropped <= 100)
        return fail("The host did not finish 600 frames with rollback and packet loss");
    const auto peer = retroz::file::readAll(dir / "peer.txt");
    if (!peer) return fail("The peer did not write a result");
    const std::string peerReport(peer->begin(), peer->end());
    if (!retroz::file::writeAtomic(dir / "done", bytes("quit")).empty())
        return fail("Peer cleanup failed");
    if (!SDL_WaitProcess(worker.process, true, &result) || result != 0)
        return fail("The peer did not finish 600 frames");
    if (!peerReport.starts_with(hostHash + " ") || peerReport == hostHash + " 0 600" ||
        !peerReport.ends_with(" 600"))
        return fail("The peer did not reach the host's corrected frame");
    netplay.stop();
    game.session.unload();

    Game reference(dir / "reference");
    if (const auto error = reference.session.load(RETROZ_TESTCORE_PATH, rom); !error.empty())
        return fail(error);
    for (unsigned frame = 0; frame < kFrames; ++frame) {
        const std::array<std::uint16_t, 2> inputs{
            frame >= 2 ? buttons(frame - 2, 0) : std::uint16_t{0},
            frame >= 3 ? buttons(frame - 3, 1) : std::uint16_t{0}};
        reference.session.runNetplayFrame(inputs, false);
    }
    std::cout << "Host " << hostReport << ", peer " << peerReport << ", reference "
              << reference.session.frameHash() << ", dropped " << link.dropped << '\n';
    return reference.session.frameHash() == hostHash
               ? 0
               : fail("Rollback differs from reference input");
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 5 && std::string_view(argv[1]) == "--client") {
        return client(retroz::platform::pathFromUtf8(argv[2]), argv[3],
                      std::string_view(argv[4]) == "mismatch");
    }
    if (argc != 2) return 1;
    try {
        return match(argv[0], std::string_view(argv[1]) == "mismatch");
    } catch (const std::exception& error) {
        return fail(error.what());
    }
}
