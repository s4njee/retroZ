#pragma once

#include "platform/Https.h"

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace retroz::emu {

struct CoreDownload {
    std::string name, version, license;
    std::string url, archiveSha256, archiveMember, binarySha256, licenseSha256;
    std::size_t archiveBytes = 0;

    bool asksLicense() const;
};

class CoreCatalog {
public:
    std::string load(const std::filesystem::path& directory, std::string_view platform,
                     std::span<const std::uint8_t> publicKey);
    const CoreDownload* find(std::string_view name) const;
    bool empty() const { return cores_.empty(); }
    std::optional<std::vector<std::uint8_t>> licenseText(const CoreDownload& core) const;

private:
    std::filesystem::path directory_;
    std::vector<CoreDownload> cores_;
};

// The package supplies the catalog, detached signature, and licenses. Its key is compiled into
// the executable during packaging. Unsigned development builds have no download catalog.
CoreCatalog bundledCoreCatalog();

// Only writes a binary after checking the archive, its individual library, and its license
// against the signed list. An existing library remains available if the update fails.
std::string installCore(const CoreDownload& core, platform::HttpsResponse response,
                        std::span<const std::uint8_t> license,
                        const std::filesystem::path& directory, std::stop_token stop = {});

class CoreDownloads {
public:
    CoreDownloads();
    const CoreCatalog& catalog() const { return catalog_; }
    void setAllowed(bool allowed);
    std::string start(std::string_view name, const std::filesystem::path& directory);
    void cancel();
    bool busy() const;
    std::optional<std::string> takeMessage();

private:
    CoreCatalog catalog_;
    platform::HttpsClient client_;
    bool allowed_ = false; // used only on the main thread
    mutable std::mutex mutex_;
    bool busy_ = false;
    std::optional<std::string> message_;
    std::jthread worker_;
};

} // namespace retroz::emu
