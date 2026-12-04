#include "text_encoding.hpp"
#include "patch_version.hpp"
#include "build_profile.hpp"
#include "window_hook.hpp"

#include <filesystem>
#include <cstdio>
#include <iterator>

namespace {
struct Selection { winhook::WindowThread game{}; bool multiple{}; };

void notify(const wchar_t* text, UINT icon) {
    const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0, written = 0;
    if (GetConsoleMode(output, &mode))
    {
        const std::wstring line = std::wstring(text) + L"\n";
        WriteConsoleW(output, line.data(), static_cast<DWORD>(line.size()), &written, nullptr);
    }
    else
    {
        const auto line = narrow(text);
        std::fputs(line.c_str(), stdout);
        std::fputc('\n', stdout);
    }
    DWORD consoleProcesses[2]{};
    if (GetConsoleProcessList(consoleProcesses, 2) <= 1)
    {
        MessageBoxW(nullptr, text, L"DDROP - Roster Groups", MB_OK | icon);
    }
}

BOOL CALLBACK findGame(HWND window, LPARAM value) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER))
    {
        return TRUE;
    }
    DWORD pid = 0;
    const DWORD thread = GetWindowThreadProcessId(window, &pid);
    if (!thread || pid == GetCurrentProcessId())
    {
        return TRUE;
    }
    const winhook::Process process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
    if (!process)
    {
        return TRUE;
    }
    wchar_t path[32768]{};
    DWORD length = static_cast<DWORD>(std::size(path));
    const bool readable = QueryFullProcessImageNameW(process.get(), 0, path, &length) != FALSE;
    if (!readable || _wcsicmp(std::filesystem::path(path).filename().c_str(), L"Darkest.exe") != 0)
    {
        return TRUE;
    }
    auto& found = *reinterpret_cast<Selection*>(value);
    if (found.game.window && found.game.process != pid)
    {
        found.multiple = true;
        return FALSE;
    }
    if (!found.game.window)
    {
        found.game = {window, pid, thread};
    }
    return TRUE;
}
}

int wmain() {
    Selection selection;
    EnumWindows(findGame, reinterpret_cast<LPARAM>(&selection));
    const auto game = selection.game;
    if (!game.window || selection.multiple)
    {
        notify(selection.multiple ? L"Leave only one instance of Darkest Dungeon running."
                                  : L"Launch Darkest Dungeon.", MB_ICONWARNING);
        return 1;
    }
    const winhook::Process process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, game.process));
    wchar_t path[32768]{};
    DWORD length = static_cast<DWORD>(std::size(path));
    if (!process || !QueryFullProcessImageNameW(process.get(), 0, path, &length) || checkSupportedBuild(path) != true)
    {
        notify(L"This build of Darkest.exe is unsupported or could not be opened.", MB_ICONERROR);
        return 2;
    }
    length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path))
    {
        return 3;
    }
    const auto file = std::filesystem::path(path).parent_path() / ddpatch::dllName;
    const winhook::Module module(LoadLibraryExW(file.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_SYSTEM32 | LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR));
    if (!module)
    {
        notify(L"Could not load DDROPlib.dll. Keep it in the same folder as DDROP.exe.", MB_ICONERROR);
        return 3;
    }
    using Version = DWORD(WINAPI*)(void*);
    const auto version = reinterpret_cast<Version>(GetProcAddress(module.get(), "RosterPatchVersion"));
    const auto callback = reinterpret_cast<HOOKPROC>(GetProcAddress(module.get(), "RosterInstallMessage"));
    if (!version || !callback || version(nullptr) != ddpatch::menuVersion)
    {
        notify(L"The DLL version does not match the DDROP launcher.", MB_ICONERROR);
        return 3;
    }

    const winhook::RequestChannel channel(game, ddpatch::installMessage, ddpatch::replyMessage);
    const winhook::MessageHook hook(channel.valid() ? SetWindowsHookExW(WH_GETMESSAGE, callback, module.get(), game.thread) : nullptr);
    const auto result = hook ? channel.exchange(0, 5000) : std::nullopt;
    if (!result)
    {
        notify(L"The game did not confirm that DDROP was loaded.", MB_ICONERROR);
        return 4;
    }
    switch (*result)
    {
    case 0: notify(L"DDROP is active. Right-click a group header or press Ctrl+M to open the group menu.", MB_ICONINFORMATION); break;
    case 2: notify(L"The game's roster is already patched. Restart the game and launch DDROP.exe.", MB_ICONWARNING); break;
    case 5: notify(L"DDROPlib.dll loaded, but DDROP could not connect to the game's window controls.", MB_ICONERROR); break;
    default: notify(L"Could not enable the DDROP roster patch.", MB_ICONERROR); break;
    }
    return static_cast<int>(*result);
}
