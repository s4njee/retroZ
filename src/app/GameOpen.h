#pragma once

#include "emu/Content.h"
#include "library/FileWork.h"

#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>

namespace retroz {

struct GameFile {
    std::filesystem::path requested;
    std::filesystem::path path;
    std::filesystem::path unavailable;
    emu::ContentSelection selection;
    std::string detectionError;
    std::optional<bool> autoPatch;
    emu::SidecarPatches sidecars;
    bool readable = false;
};

struct GameCheckOptions {
    std::optional<bool> autoPatch; // Omit to leave patch discovery to the synchronous loader.
    bool coreOverride = false;
};

// Checks the game and its disc files before identifying the content. On Windows files
// marked for recall are read through before a core opens them on the window thread.
GameFile checkGameFile(const std::filesystem::path& requested, std::stop_token stop = {},
                       GameCheckOptions options = {});

// A replacement can start while a cancelled inspection drains on a blocked provider.
class GameOpen {
public:
    using Check =
        std::function<GameFile(const std::filesystem::path&, std::stop_token, GameCheckOptions)>;
    explicit GameOpen(Check check = checkGameFile);
    ~GameOpen();
    GameOpen(const GameOpen&) = delete;
    GameOpen& operator=(const GameOpen&) = delete;

    void request(std::filesystem::path path, GameCheckOptions options = {});
    void cancel();
    bool pending() const { return requested_.has_value(); }
    std::optional<GameFile> poll();

private:
    Check check_;
    std::optional<std::filesystem::path> requested_;
    std::stop_source stop_;
    library::FileWork<GameFile> work_;
};

} // namespace retroz
