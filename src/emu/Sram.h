#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace retroz::emu {

// Persists a core's battery-backed save RAM (RETRO_MEMORY_SAVE_RAM) to a .srm file.
// The memory belongs to the core; this class only reads and fills it.
class Sram {
public:
    struct Snapshot {
        std::filesystem::path file;
        std::vector<std::uint8_t> bytes;
        std::string write() const;
    };

    // `memory` may be null / `size` 0 for games without battery saves.
    void attach(void* memory, std::size_t size, std::filesystem::path file);
    void detach();
    bool attached() const { return memory_ != nullptr && size_ > 0; }

    // Copies the .srm file into the core's memory. Missing file is not an error.
    // Returns false if the file exists but could not be read.
    bool load();

    // Writes the memory to disk if it changed since the last load/save (or always, if `force`).
    // Returns an error message, empty on success or when nothing needed saving.
    std::string save(bool force = false);
    // The worker gets a copy. Only the emulation thread reads the core's memory and
    // records a successful write so a newer change can still be detected.
    std::optional<Snapshot> snapshot(bool force = false) const;
    void recordSaved(Snapshot written);

    bool dirty() const;
    const std::filesystem::path& file() const { return file_; }

private:
    std::uint8_t* memory_ = nullptr;
    std::size_t size_ = 0;
    std::filesystem::path file_;
    std::vector<std::uint8_t> lastSaved_;
};

} // namespace retroz::emu
