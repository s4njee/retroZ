// Explorer entry point. The console executable remains available for scripts and logs.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <filesystem>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR arguments, int) {
    std::wstring path(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
    if (size == 0 || size >= path.size()) return 1;
    path.resize(size);
    const auto executable = std::filesystem::path(path).parent_path() / L"retroz.exe";
    std::wstring command = L"\"" + executable.native() + L"\" " + arguments;
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(executable.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &child)) {
        const auto message = L"Could not start " + executable.native() + L" (Windows error " +
                             std::to_wstring(GetLastError()) + L"). Extract the whole retroZ ZIP.";
        MessageBoxW(nullptr, message.c_str(), L"retroZ", MB_OK | MB_ICONERROR);
        return 1;
    }
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return 0;
}
