#pragma once

#include <filesystem>
#include <string_view>

namespace retroz::platform {

// Best-effort local report for an unhandled Windows x64 or ARM64 exception. It records module
// offsets so the matching release symbols can be used on a different machine.
class CrashReport {
public:
    CrashReport(const std::filesystem::path& dataDir, std::string_view version, bool interactive);
    ~CrashReport();
    CrashReport(const CrashReport&) = delete;
    CrashReport& operator=(const CrashReport&) = delete;

private:
    [[maybe_unused]] bool installed_ = false;
};

} // namespace retroz::platform
