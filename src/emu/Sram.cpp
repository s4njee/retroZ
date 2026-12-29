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
    lastSaved_.assign(memory_, memory_ + size_);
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
    if (!attached() || (!force && !dirty())) return {};
    if (unreadable_)
        return platform::pathToUtf8(file_) + " could not be read, so it was not replaced";
    std::vector<std::uint8_t> snapshot(memory_, memory_ + size_);
    if (auto err = file::writeAtomic(file_, snapshot); !err.empty()) return err;
    lastSaved_ = std::move(snapshot);
    log::debug("Saved {}", platform::pathToUtf8(file_));
    return {};
}

} // namespace retroz::emu
