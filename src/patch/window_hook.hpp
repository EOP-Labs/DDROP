#pragma once

#include <windows.h>
#include <optional>
#include <utility>

namespace winhook {
template<class Handle, auto Close> class Owner {
public:
    explicit Owner(Handle handle = nullptr) : handle_(handle) {}
    ~Owner() {
        if (handle_)
        {
            Close(handle_);
        }
    }
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;
    Owner(Owner&& other) noexcept : handle_(std::exchange(other.handle_, nullptr)) {}
    [[nodiscard]] Handle get() const { return handle_; }
    explicit operator bool() const { return handle_ != nullptr; }
private:
    Handle handle_;
};

using Process = Owner<HANDLE, CloseHandle>;
using Module = Owner<HMODULE, FreeLibrary>;
using MessageHook = Owner<HHOOK, UnhookWindowsHookEx>;

struct WindowThread {
    HWND window{};
    DWORD process{};
    DWORD thread{};

    [[nodiscard]] bool stillMatches() const {
        DWORD currentProcess = 0;
        const auto currentThread = GetWindowThreadProcessId(window, &currentProcess);
        return currentThread && thread == currentThread && process == currentProcess;
    }
};

class RequestChannel {
public:
    RequestChannel(WindowThread target, const wchar_t* request, const wchar_t* reply)
        : target_(target), request_(RegisterWindowMessageW(request)), reply_(RegisterWindowMessageW(reply)),
          owner_(GetCurrentThreadId()) {
        MSG message{};
        PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    }

    [[nodiscard]] bool valid() const { return request_ && reply_ && target_.stillMatches(); }
    [[nodiscard]] std::optional<WPARAM> exchange(LPARAM payload, DWORD timeout) const {
        if (GetCurrentThreadId() != owner_ || !valid())
        {
            return std::nullopt;
        }
        MSG message{};
        while (PeekMessageW(&message, nullptr, reply_, reply_, PM_REMOVE))
        {
        }
        if (!PostMessageW(target_.window, request_, owner_, payload))
        {
            return std::nullopt;
        }
        const auto deadline = GetTickCount64() + timeout;
        do
        {
            while (PeekMessageW(&message, nullptr, reply_, reply_, PM_REMOVE))
            {
                if (static_cast<DWORD>(message.lParam) == target_.process)
                {
                    return message.wParam;
                }
            }
            if (!target_.stillMatches())
            {
                return std::nullopt;
            }
            Sleep(15);
        }
        while (GetTickCount64() < deadline);
        return std::nullopt;
    }
private:
    WindowThread target_;
    UINT request_;
    UINT reply_;
    DWORD owner_;
};
}
