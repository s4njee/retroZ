#include "emu/Sram.h"

#include "platform/Platform.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <cstring>
#include <system_error>

namespace retroz::emu {

void Sram::attach(void* memory, std::size_t size, std::filesystem::path file) {
    memory_ = static_cast<std::uint8_t*>(memory);
    size_ = memory ? size : 0;
    file_ = std::move(file);
    if (attached())
        lastSaved_.assign(memory_, memory_ + size_);
    else
        lastSaved_.clear();
    unreadable_ = false;
}

void Sram::detach() {
    memory_ = nullptr;
    size_ = 0;
    lastSaved_.clear();
    unreadable_ = false;
}

bool Sram::load() {
    if (!attached()) return true;
    std::error_code ec;
    unreadable_ = false;
    // An error here (a folder that can't be searched, a share that went away) isn't "no save".
    const bool exists = std::filesystem::exists(file_, ec);
    if (!exists && !ec) return true;

    const auto data = exists ? file::readAll(file_) : std::nullopt;
    if (!data) {
        unreadable_ = true;
        log::warn("Could not read save file {}", platform::pathToUtf8(file_));
        return false;
    }
    if (data->size() != size_) {
        log::warn("Save file {} is {} bytes, the game expects {}; loading what fits",
                  platform::pathToUtf8(file_), data->size(), size_);
    }
    std::memcpy(memory_, data->data(), std::min(size_, data->size()));
    lastSaved_.assign(memory_, memory_ + size_);
    log::info("Loaded save {}", platform::pathToUtf8(file_));
    return true;
}

bool Sram::dirty() const {
    return attached() && std::memcmp(memory_, lastSaved_.data(), size_) != 0;
}

std::string Sram::save(bool force) {
    if (unreadable_ && attached() && (force || dirty()))
        return platform::pathToUtf8(file_) + " could not be read, so it was not replaced";
    auto write = snapshot(force);
    if (!write) return {};
    if (auto err = write->write(); !err.empty()) return err;
    recordSaved(std::move(*write));
    return {};
}

std::optional<Sram::Snapshot> Sram::snapshot(bool force) const {
    if (unreadable_ || !attached() || (!force && !dirty())) return std::nullopt;
    return Snapshot{file_, std::vector<std::uint8_t>(memory_, memory_ + size_)};
}

void Sram::recordSaved(Snapshot written) { lastSaved_ = std::move(written.bytes); }

std::string Sram::Snapshot::write() const {
    if (auto err = file::writeAtomic(file, bytes); !err.empty()) return err;
    log::debug("Saved {}", platform::pathToUtf8(file));
    return {};
}

} // namespace retroz::emu
