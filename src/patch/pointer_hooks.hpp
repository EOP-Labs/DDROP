#pragma once

#include <windows.h>
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace winhook {
struct PointerHook {
    std::uintptr_t address;
    void* expected;
    void* replacement;
};
enum class HookResult { installed, mismatch, protection };

inline HookResult installPointerHooks(std::span<const PointerHook> hooks) {
    if (hooks.empty())
    {
        return HookResult::mismatch;
    }
    SYSTEM_INFO system{};
    GetSystemInfo(&system);
    struct Page { void* address; DWORD protection{}; };
    std::vector<Page> pages;
    for (const auto& hook : hooks)
    {
        if (!hook.address || hook.address % alignof(void*) ||
            !hook.expected || !hook.replacement)
        {
            return HookResult::mismatch;
        }
        auto* page = reinterpret_cast<void*>(hook.address - hook.address % system.dwPageSize);
        if (std::none_of(pages.begin(), pages.end(), [page](const Page& item) { return item.address == page; }))
        {
            pages.push_back({page});
        }
    }
    const auto restore = [&](std::size_t count) {
        bool ok = true;
        for (std::size_t i = 0; i < count; ++i)
        {
            DWORD ignored = 0;
            if (!VirtualProtect(pages[i].address, system.dwPageSize, pages[i].protection, &ignored))
            {
                ok = false;
            }
        }
        return ok;
    };
    for (std::size_t i = 0; i < pages.size(); ++i)
    {
        if (!VirtualProtect(pages[i].address, system.dwPageSize, PAGE_READWRITE, &pages[i].protection))
        {
            restore(i);
            return HookResult::protection;
        }
    }
    std::size_t installed = 0;
    for (; installed < hooks.size(); ++installed)
    {
        const auto& hook = hooks[installed];
        if (InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(hook.address),
                                              hook.replacement, hook.expected) != hook.expected)
        {
            break;
        }
    }
    const auto rollback = [&] {
        while (installed)
        {
            const auto& hook = hooks[--installed];
            InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(hook.address),
                                              hook.expected, hook.replacement);
        }
    };
    const bool complete = installed == hooks.size();
    if (!complete)
    {
        rollback();
    }
    if (!restore(pages.size()))
    {
        if (complete)
        {
            for (std::size_t i = installed; i > 0; --i)
            {
                const auto& hook = hooks[i - 1];
                DWORD ignored = 0;
                if (VirtualProtect(reinterpret_cast<void*>(hook.address), sizeof(void*), PAGE_READWRITE, &ignored))
                {
                    InterlockedCompareExchangePointer(reinterpret_cast<void* volatile*>(hook.address), hook.expected, hook.replacement);
                }
            }
        }
        restore(pages.size());
        return HookResult::protection;
    }
    return complete ? HookResult::installed : HookResult::mismatch;
}
}
