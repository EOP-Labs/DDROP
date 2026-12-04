#include "runtime.hpp"

extern "C" __declspec(dllexport) DWORD WINAPI RosterPatchVersion(void*) {
    return ddpatch::menuVersion;
}

extern "C" __declspec(dllexport) LRESULT CALLBACK RosterInstallMessage(int code, WPARAM mode, LPARAM data) {
    if (code == HC_ACTION && mode == PM_REMOVE)
    {
        const auto* message = reinterpret_cast<const MSG*>(data);
        const UINT request = RegisterWindowMessageW(ddpatch::installMessage);
        if (request && message->message == request)
        {
            const auto result = ddpatch::RosterRuntime::instance().install(message->hwnd);
            const UINT reply = RegisterWindowMessageW(ddpatch::replyMessage);
            if (reply)
            {
                PostThreadMessageW(static_cast<DWORD>(message->wParam), reply, result, GetCurrentProcessId());
            }
        }
    }
    return CallNextHookEx(nullptr, code, mode, data);
}
