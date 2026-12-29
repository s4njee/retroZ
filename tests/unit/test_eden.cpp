#include "TestUtil.h"
#include "platform/ExternalLauncher.h"
#include "platform/Platform.h"
#include "systems/Systems.h"
#include "util/File.h"

#include <doctest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

namespace fs = std::filesystem;
namespace platform = retroz::platform;
using retroz::test::TempDir;

namespace {

constexpr auto kEden = platform::EmulatorId::Eden;

void makeExecutable(const fs::path& path, const std::string& content) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << content;
    fs::permissions(path, fs::perms::owner_exec, fs::perm_options::add);
}

} // namespace

TEST_CASE("Switch extensions are recognized without adding a libretro system") {
    for (const auto* name : {"game.xci", "GAME.NSP", "Homebrew.NrO"}) {
        const auto ext = retroz::file::extensionLower(name);
        CHECK(retroz::systems::isSwitchExtension(ext));
        CHECK(retroz::systems::forExtension(ext) == nullptr);
    }
    for (const auto* name : {"game.xci.zip", "archive.nsz", "disk.iso", "no_extension"}) {
        CHECK_FALSE(retroz::systems::isSwitchExtension(retroz::file::extensionLower(name)));
    }
}

TEST_CASE("Eden executable lookup honors settings, the local install, then PATH") {
    if (platform::currentOs() != platform::Os::Linux) return;
    TempDir temp;
    const auto configured = temp / "custom install/eden";
    const auto home = temp / "home";
    const auto local = home / ".local/bin/eden";
    const auto path = temp / "other bin/eden";
    const auto search =
        platform::pathToUtf8(temp / "not here") + ":" + platform::pathToUtf8(path.parent_path());
    makeExecutable(configured, "#!/bin/sh\n");
    makeExecutable(local, "#!/bin/sh\n");
    makeExecutable(path, "#!/bin/sh\n");
    CHECK(platform::findEmulator(kEden, configured, home, search).path == configured);
    CHECK(platform::findEmulator(kEden, {}, home, search).path == local);
    fs::remove(local);
    CHECK(platform::findEmulator(kEden, {}, home, search).path == path);
    const auto missing = temp / "missing configured executable";
    const auto bad = platform::findEmulator(kEden, missing, home, search);
    CHECK(bad.path.empty()); // An explicit path never falls through to another emulator.
    CHECK(bad.error.find(platform::pathToUtf8(missing)) != std::string::npos);
    fs::permissions(path, fs::perms::owner_exec, fs::perm_options::remove);
    const auto absent = platform::findEmulator(kEden, {}, home, search);
    CHECK(absent.path.empty());
    CHECK(absent.error.find("tools/install-eden.py") != std::string::npos);
    CHECK(absent.error.find(platform::pathToUtf8(local)) != std::string::npos);
}

TEST_CASE("Eden gets a single absolute game argument and only one child runs at a time") {
    if (platform::currentOs() == platform::Os::Windows) return;
    using namespace std::chrono_literals;
    TempDir temp;
    const auto executable = temp / "fake emulator/eden";
    const auto game = temp / platform::pathFromUtf8("遊び ; \"$(false)\".NRO");
    std::ofstream(game) << "fixture";
    makeExecutable(executable, "#!/bin/sh\n"
                               "[ \"$#\" = 2 ] && [ \"$1\" = --game ] || exit 99\n"
                               "printf '%s' \"$2\" > \"$2.args\"\n"
                               "for i in 1 2 3 4 5; do\n"
                               "    [ ! -f \"$2.done\" ] || exit 23\n"
                               "    sleep 1\n"
                               "done\n"
                               "exit 98\n");
    platform::ExternalLauncher child;
    CHECK(child.start(kEden, executable, temp / "missing.xci").find("Switch file not found") !=
          std::string::npos);
    CHECK_FALSE(child.active());
    REQUIRE(child.start(kEden, executable, game).empty());
    CHECK(child.active());
    CHECK_FALSE(child.start(kEden, executable, game).empty());
    CHECK_FALSE(child.pollExit());
    std::ofstream(game.string() + ".done").put('\n');
    std::optional<int> code;
    for (auto deadline = std::chrono::steady_clock::now() + 4s;
         !code && std::chrono::steady_clock::now() < deadline;) {
        code = child.pollExit();
        if (!code) std::this_thread::sleep_for(10ms);
    }
    REQUIRE(code.has_value());
    CHECK(*code == 23);
    CHECK_FALSE(child.active());
    std::ifstream args(game.string() + ".args");
    std::string received;
    std::getline(args, received);
    CHECK(received == platform::pathToUtf8(game));
    makeExecutable(executable, "#!/no/such/interpreter\n");
    CHECK(child.start(kEden, executable, game).find("Could not start Eden") != std::string::npos);
    CHECK_FALSE(child.active());
}

TEST_CASE("macOS Eden lookup accepts app bundles and prefers the user's Applications folder") {
    if (platform::currentOs() != platform::Os::MacOS) return;
    TempDir temp;
    const auto custom = temp / "custom install/eden.app";
    const auto home = temp / "home";
    const auto system = temp / "system Applications";
    const auto inner = fs::path("Contents/MacOS/eden");
    const auto userExecutable = home / "Applications/eden.app" / inner;
    const auto systemExecutable = system / "eden.app" / inner;
    const auto onPath = temp / "tools/eden";
    const auto search = platform::pathToUtf8(onPath.parent_path());
    for (const auto& exe : {custom / inner, userExecutable, systemExecutable, onPath}) {
        makeExecutable(exe, "#!/bin/sh\n");
    }
    CHECK(platform::findEmulator(kEden, custom, home, search, system).path == custom / inner);
    CHECK(platform::findEmulator(kEden, {}, home, search, system).path == userExecutable);
    fs::remove(userExecutable);
    CHECK(platform::findEmulator(kEden, {}, home, search, system).path == systemExecutable);
    fs::remove(systemExecutable);
    CHECK(platform::findEmulator(kEden, {}, home, search, system).path == onPath);
    const auto missing = temp / "missing.app";
    const auto result = platform::findEmulator(kEden, missing, home, search, system);
    CHECK(result.path.empty());
    CHECK(result.error.find(platform::pathToUtf8(missing)) != std::string::npos);
}

TEST_CASE("standalone emulators find a Flatpak only when it is installed") {
    if (platform::currentOs() != platform::Os::Linux) return;
    TempDir work;
    const auto home = work / "home";
    const auto search = work / "bin";
    const auto flatpak = search / "flatpak";
    const auto installs = work / "flatpak";
    makeExecutable(flatpak, "#!/bin/sh\n");
    const auto path = platform::pathToUtf8(search);
    constexpr auto kAzahar = platform::EmulatorId::Azahar;
    CHECK_FALSE(platform::findEmulator(kAzahar, {}, home, path, {}, {}, installs).error.empty());
    fs::create_directories(installs / "app/org.azahar_emu.Azahar/current/active");
    const auto found = platform::findEmulator(kAzahar, {}, home, path, {}, {}, installs);
    CHECK(found.error.empty());
    CHECK(found.path == flatpak);
    CHECK(found.prefix == std::vector<std::string>{"run", "org.azahar_emu.Azahar"});
}

TEST_CASE("Windows Eden lookup honors the local install and semicolon-separated PATH") {
    if (platform::currentOs() != platform::Os::Windows) return;
    TempDir temp;
    const auto programs = temp / "Local AppData/Programs";
    const auto installed = programs / "Eden/eden.exe";
    const auto explicitPath = temp / platform::pathFromUtf8("Eden 遊び/eden.EXE");
    const auto onPath = temp / "Other programs/eden.exe";
    const auto script = temp / "Eden.cmd";
    for (const auto& path : {installed, explicitPath, onPath, script}) {
        fs::create_directories(path.parent_path());
        std::ofstream(path) << "fixture";
    }
    const auto search = platform::pathToUtf8(temp / "missing") + ";\"" +
                        platform::pathToUtf8(onPath.parent_path()) + "\"";
    const auto find = [&](const fs::path& configured) {
        return platform::findEmulator(kEden, configured, temp / "home", search, {}, programs);
    };
    CHECK(find(explicitPath).path == explicitPath);
    CHECK(find({}).path == installed);
    fs::remove(installed);
    CHECK(find({}).path == onPath);
    CHECK(find(script).path.empty());
    fs::remove(onPath);
    CHECK(find({}).error.find("  python tools/install-eden.py") != std::string::npos);
}
