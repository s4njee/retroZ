#include "emu/CoreCatalog.h"

#include "CoreCatalogKey.h"
#include "config/Ini.h"
#include "emu/Archive.h"
#include "platform/Platform.h"
#include "platform/Signatures.h"
#include "systems/Systems.h"
#include "util/File.h"
#include "util/Log.h"

#include <algorithm>
#include <charconv>
#include <exception>
#include <format>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;

namespace retroz::emu {
namespace {

constexpr std::size_t kMaxArchive = 384 * 1024 * 1024;

std::optional<std::vector<std::uint8_t>> readLimited(const fs::path& path, std::size_t limit) {
    std::error_code ec;
    const auto size = fs::file_size(path, ec);
    if (ec || size > limit) return std::nullopt;
    auto data = file::readAll(path);
    return data && data->size() == size ? std::move(data) : std::nullopt;
}

bool isDigest(std::string_view value) {
    return value.size() == 64 && std::ranges::all_of(value, [](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
           });
}

bool isCoreName(std::string_view value) {
    return !value.empty() && value.size() <= 80 && std::ranges::all_of(value, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '_';
    });
}

} // namespace

bool CoreDownload::asksLicense() const {
    return license.find("non-commercial") != std::string::npos || license.starts_with("GPL-3");
}

std::string CoreCatalog::load(const fs::path& directory, std::string_view expectedPlatform,
                              std::span<const std::uint8_t> publicKey) {
    cores_.clear();
    directory_.clear();
    const auto data = readLimited(directory / "core-catalog.ini", 512 * 1024);
    const auto signature = readLimited(directory / "core-catalog.sig", 4096);
    if (!data || !signature) return "Core download list is missing";
    if (!platform::verifyRsaSha256(*data, *signature, publicKey))
        return "Core download list signature does not match this build";

    const std::string_view text(reinterpret_cast<const char*>(data->data()), data->size());
    std::vector<std::string> warnings;
    const auto ini = config::Ini::parse(text, &warnings);
    if (!warnings.empty() || ini.get("catalog", "version") != "1" ||
        ini.get("catalog", "platform") != expectedPlatform) {
        return "Invalid core download list for this platform";
    }

    std::vector<CoreDownload> entries;
    for (const auto& section : ini.sections()) {
        if (section.name == "catalog") continue;
        const auto get = [&](std::string_view key) {
            return std::string(ini.get(section.name, key).value_or(""));
        };
        CoreDownload core{
            section.name,         get("version"),        get("license"),
            get("url"),           get("archive_sha256"), get("archive_member"),
            get("binary_sha256"), get("license_sha256"), 0,
        };
        const auto bytes = get("archive_bytes");
        const auto* end = bytes.data() + bytes.size();
        const auto [p, err] = std::from_chars(bytes.data(), end, core.archiveBytes);
        if (!isCoreName(core.name) || core.version.empty() || core.license.empty() ||
            !core.url.starts_with("https://buildbot.libretro.com/") ||
            (!core.url.ends_with(".zip") && !core.url.ends_with(".7z")) ||
            core.archiveMember.empty() || err != std::errc{} || p != end ||
            core.archiveBytes == 0 || core.archiveBytes > kMaxArchive ||
            !isDigest(core.archiveSha256) || !isDigest(core.binarySha256) ||
            !isDigest(core.licenseSha256)) {
            return std::format("Invalid download entry for {}", section.name);
        }
        entries.push_back(std::move(core));
    }
    if (entries.empty()) return "Core download list is empty";
    cores_ = std::move(entries);
    directory_ = directory;
    return {};
}

const CoreDownload* CoreCatalog::find(std::string_view name) const {
    const auto it = std::ranges::find(cores_, name, &CoreDownload::name);
    return it == cores_.end() ? nullptr : &*it;
}

std::optional<std::vector<std::uint8_t>> CoreCatalog::licenseText(const CoreDownload& core) const {
    if (!isCoreName(core.name)) return std::nullopt;
    auto license = readLimited(directory_ / "core-licenses" / (core.name + ".txt"), 256 * 1024);
    if (!license) // where the Windows package keeps them
        license = readLimited(directory_ / "licenses/cores" / (core.name + ".txt"), 256 * 1024);
    if (!license || platform::sha256Hex(*license) != core.licenseSha256) return std::nullopt;
    return license;
}

CoreCatalog bundledCoreCatalog() {
    CoreCatalog catalog;
    constexpr std::size_t keySize = sizeof(kCoreCatalogKey) - 1;
    if (keySize == 0) return catalog;
    const auto* key = reinterpret_cast<const std::uint8_t*>(kCoreCatalogKey);
    const auto base = platform::executableDir();
    auto directory = base;
    if (platform::currentOs() == platform::Os::Linux && base.filename().empty())
        directory = base.parent_path();
    if (platform::currentOs() == platform::Os::Linux && directory.filename() == "bin") {
        directory = directory.parent_path() / "share" / "retroz";
    }
    if (auto error = catalog.load(directory, platform::coreCatalogPlatform(), {key, keySize});
        !error.empty())
        log::warn("{}", error);
    return catalog;
}

std::string installCore(const CoreDownload& core, platform::HttpsResponse response,
                        std::span<const std::uint8_t> license, const fs::path& directory,
                        std::stop_token stop) {
    if (stop.stop_requested() || response.error == platform::HttpsError::Cancelled)
        return "Download cancelled";
    if (!response.ok()) {
        if (!response.message.empty()) return response.message;
        if (response.status) return std::format("HTTP {}", response.status);
        return "Could not download the core";
    }
    if (!isCoreName(core.name) || platform::sha256Hex(license) != core.licenseSha256)
        return "Core license does not match the signed list";
    if (response.body.size() != core.archiveBytes ||
        platform::sha256Hex(response.body) != core.archiveSha256) {
        return "Download changed since this retroZ build or did not match its checksum";
    }
    if (stop.stop_requested()) return "Download cancelled";
    Archive::Problem problem{};
    auto archive =
        Archive::open(std::move(response.body), core.url.ends_with(".7z") ? "7z" : "zip", problem);
    if (!archive) return "Could not open the verified core archive";
    for (unsigned i = 0; i < archive->count(); ++i) {
        if (stop.stop_requested()) return "Download cancelled";
        if (archive->name(i) != core.archiveMember) continue;
        const auto library = archive->extract(i);
        if (!library || platform::sha256Hex(*library) != core.binarySha256)
            return "Core binary does not match the signed list";
        if (stop.stop_requested()) return "Download cancelled";
        const auto name = systems::coreFileName(core.name, platform::currentOs());
        if (const auto err =
                file::writeAtomic(directory / "core-licenses" / (core.name + ".txt"), license);
            !err.empty()) {
            return err;
        }
        return file::writeAtomic(directory / name, *library);
    }
    return "The verified archive does not contain this core";
}

CoreDownloads::CoreDownloads() : catalog_(bundledCoreCatalog()) {}

void CoreDownloads::setAllowed(bool allowed) {
    allowed_ = allowed;
    client_.setAllowed(allowed);
    if (!allowed) cancel();
}

std::string CoreDownloads::start(std::string_view name, const fs::path& directory) {
    if (!allowed_) return "TURN ON ALLOW NETWORK ACCESS IN OPTIONS.";
    const auto* download = catalog_.find(name);
    if (!download) return "THIS BUILD HAS NO SIGNED DOWNLOAD FOR THAT CORE.";
    if (busy()) return "A CORE DOWNLOAD IS ALREADY RUNNING.";
    auto license = catalog_.licenseText(*download);
    if (!license) return "THE CORE LICENSE FAILED VERIFICATION.";
    if (directory.empty()) return "CHOOSE A CORES FOLDER IN SETUP PATHS.";
    auto job = client_.get({download->url, download->archiveBytes, std::chrono::minutes(5)});
    {
        const std::scoped_lock lock(mutex_);
        busy_ = true;
        message_.reset();
    }
    worker_ = std::jthread([this, core = *download, job = std::move(job),
                            license = std::move(*license), directory](std::stop_token stop) {
        const std::stop_callback cancelDownload(stop, [&] { job->cancel(); });
        std::string result;
        try {
            std::optional<platform::HttpsResponse> response;
            while (!stop.stop_requested() && !(response = job->takeResponse())) {
                std::this_thread::sleep_for(std::chrono::milliseconds(30));
            }
            result = response ? installCore(core, std::move(*response), license, directory, stop)
                              : "Download cancelled";
            if (result.empty()) result = std::format("Installed {} {}", core.name, core.version);
        } catch (const std::exception& e) {
            result = std::format("Could not install the core: {}", e.what());
        }
        const std::scoped_lock lock(mutex_);
        message_ = std::move(result);
        busy_ = false;
    });
    return {};
}

void CoreDownloads::cancel() { worker_.request_stop(); }

bool CoreDownloads::busy() const {
    const std::scoped_lock lock(mutex_);
    return busy_;
}

std::optional<std::string> CoreDownloads::takeMessage() {
    const std::scoped_lock lock(mutex_);
    return std::exchange(message_, std::nullopt);
}

} // namespace retroz::emu
