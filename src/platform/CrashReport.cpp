#include "platform/CrashReport.h"

#if defined(_WIN32) && defined(_MSC_VER) && (defined(_M_X64) || defined(_M_ARM64))
#define RETROZ_WINDOWS_CRASH_REPORT
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

namespace {

struct ReportDestination {
    std::filesystem::path directory;
    std::filesystem::path file;
    std::string header;
    std::wstring notice;
    LPTOP_LEVEL_EXCEPTION_FILTER previous = nullptr;
    volatile LONG writing = 0;
};

ReportDestination destination;

#if defined(_M_ARM64)
constexpr auto kWindowsArchitecture = "ARM64";
constexpr DWORD64 kReturnAddressOffset = 4;
DWORD64 programCounter(const CONTEXT& context) { return context.Pc; }
DWORD64 stackPointer(const CONTEXT& context) { return context.Sp; }
#else
constexpr auto kWindowsArchitecture = "x64";
constexpr DWORD64 kReturnAddressOffset = 1;
DWORD64 programCounter(const CONTEXT& context) { return context.Rip; }
DWORD64 stackPointer(const CONTEXT& context) { return context.Rsp; }
#endif

bool writeText(HANDLE file, std::string_view text) {
    const auto size = static_cast<DWORD>(text.size());
    DWORD written = 0;
    return WriteFile(file, text.data(), size, &written, nullptr) && written == size;
}

bool writeFrame(HANDLE file, unsigned index, DWORD64 address) {
    MEMORY_BASIC_INFORMATION memory{};
    if (!VirtualQuery(reinterpret_cast<void*>(address), &memory, sizeof(memory)) ||
        memory.Type != MEM_IMAGE) {
        return writeText(file, "  (frame outside a loaded module)\r\n");
    }

    std::array<wchar_t, MAX_PATH> module{};
    const DWORD length = GetModuleFileNameW(static_cast<HMODULE>(memory.AllocationBase),
                                            module.data(), static_cast<DWORD>(module.size()));
    const wchar_t* name = length > 0 && length < module.size() ? module.data() : L"unknown";
    if (const auto* slash = std::wcsrchr(name, L'\\')) name = slash + 1;
    std::array<char, MAX_PATH * 4> utf8{};
    if (!WideCharToMultiByte(CP_UTF8, 0, name, -1, utf8.data(), static_cast<int>(utf8.size()),
                             nullptr, nullptr)) {
        return writeText(file, "  (module name unavailable)\r\n");
    }
    const auto offset = address - reinterpret_cast<DWORD64>(memory.AllocationBase);
    std::array<char, MAX_PATH * 4 + 48> line{};
    const int size = std::snprintf(line.data(), line.size(), "  #%02u %s+0x%llx\r\n", index,
                                   utf8.data(), static_cast<unsigned long long>(offset));
    return size > 0 && static_cast<std::size_t>(size) < line.size() &&
           writeText(file, {line.data(), static_cast<std::size_t>(size)});
}

// A damaged stack can make unwinding fail. Keep any frames already written.
bool caller(CONTEXT& context, DWORD64 instruction) {
    const auto previousStack = stackPointer(context);
#if defined(_M_ARM64)
    const auto previousAddress = programCounter(context);
#endif
    __try {
        DWORD64 base = 0;
        if (const auto function = RtlLookupFunctionEntry(instruction, &base, nullptr)) {
            void* handler = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, instruction, function, &context, &handler,
                             &frame, nullptr);
        } else {
#if defined(_M_ARM64)
            // An ARM64 leaf can return through LR without allocating a stack frame.
            context.Pc = context.Lr;
#else
            // A leaf function has no unwind entry and returns to the top of the stack.
            const auto* stack = reinterpret_cast<const void*>(context.Rsp);
            if (!ReadProcessMemory(GetCurrentProcess(), stack, &context.Rip, sizeof(context.Rip),
                                   nullptr))
                return false;
            context.Rsp += sizeof(context.Rip);
#endif
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
#if defined(_M_ARM64)
    return context.Sp > previousStack ||
           (context.Sp == previousStack && context.Pc != previousAddress);
#else
    return context.Rsp > previousStack;
#endif
}

LONG WINAPI recordException(EXCEPTION_POINTERS* exception) {
    if (InterlockedExchange(&destination.writing, 1) != 0 || !exception ||
        !exception->ExceptionRecord || !exception->ContextRecord)
        return EXCEPTION_CONTINUE_SEARCH;

    CreateDirectoryW(destination.directory.c_str(), nullptr);
    const auto file = CreateFileW(destination.file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                                  CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return EXCEPTION_CONTINUE_SEARCH;

    std::array<char, 96> heading{};
    const int size = std::snprintf(heading.data(), heading.size(),
                                   "Exception code 0x%08lx\r\nStack (module-relative offsets)\r\n",
                                   exception->ExceptionRecord->ExceptionCode);
    bool written = size > 0 && static_cast<std::size_t>(size) < heading.size() &&
                   writeText(file, destination.header) &&
                   writeText(file, {heading.data(), static_cast<std::size_t>(size)});

    CONTEXT context = *exception->ContextRecord;
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits(&low, &high);
    for (unsigned index = 0; written && index < 32; ++index) {
        // A caller's saved instruction pointer is immediately after the call.
        const auto address = programCounter(context);
        const auto offset = index == 0 ? 0 : kReturnAddressOffset;
        if (address <= offset) break;
        const auto instruction = address - offset;
        written = writeFrame(file, index, instruction);
        const auto stack = stackPointer(context);
#if defined(_M_ARM64)
        const auto unwindAddress = instruction;
#else
        const auto unwindAddress = address;
#endif
        if (stack < low || stack > high - sizeof(DWORD64) || !caller(context, unwindAddress))
            break;
    }
    CloseHandle(file);
    if (!written) return EXCEPTION_CONTINUE_SEARCH;
    if (!destination.notice.empty()) {
        MessageBoxW(nullptr, destination.notice.c_str(), L"retroZ", MB_OK | MB_ICONERROR);
    } else {
        writeText(
            GetStdHandle(STD_ERROR_HANDLE),
            "retroZ stopped with an error. See the active data folder's crashes subfolder.\r\n");
    }
    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace
#endif

namespace retroz::platform {

CrashReport::CrashReport(const std::filesystem::path& dataDir, std::string_view version,
                         bool interactive) {
#if defined(RETROZ_WINDOWS_CRASH_REPORT)
    if (dataDir.empty()) return;
    FILETIME started{};
    GetSystemTimeAsFileTime(&started);
    const auto ticks =
        (static_cast<std::uint64_t>(started.dwHighDateTime) << 32) | started.dwLowDateTime;
    destination.directory = dataDir / "crashes";
    destination.file = destination.directory / ("retroz-" + std::to_string(ticks) + "-" +
                                                std::to_string(GetCurrentProcessId()) + ".txt");
    destination.header = "retroZ " + std::string(version) + " on Windows " +
                         kWindowsArchitecture + "\r\n";
    destination.notice = interactive ? L"retroZ stopped with an error. You can review its crash "
                                       L"report here:\n\n" +
                                           destination.file.native()
                                     : std::wstring{};
    destination.writing = 0;
    destination.previous = SetUnhandledExceptionFilter(recordException);
    installed_ = true;
#else
    (void)dataDir;
    (void)version;
    (void)interactive;
#endif
}

CrashReport::~CrashReport() {
#if defined(RETROZ_WINDOWS_CRASH_REPORT)
    if (installed_) SetUnhandledExceptionFilter(destination.previous);
#endif
}

} // namespace retroz::platform
