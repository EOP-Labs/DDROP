#include "runtime.hpp"
#include <utility>
#include "jit_bridge.hpp"
#include "pointer_hooks.hpp"
#include "relative_call.hpp"

namespace ddpatch {
InstallResult RosterRuntime::installHooks() {
    if (installed)
    {
        return Ok;
    }
    wchar_t path[32768]{};
    const DWORD length = GetModuleFileNameW(nullptr, path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path))
    {
        return UnsupportedImage;
    }
    const auto build = identifyBuild(path);
    if (!build || !*build)
    {
        return UnsupportedImage;
    }
    profile = **build;
    const auto base = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(nullptr));
    const auto slotAddress = base + profile.rosterVtable + profile.showRosterChromeSlot;
    const auto expected = base + profile.showRosterChrome;
    const auto updateAddress = base + profile.rosterVtable + profile.updateSlot;
    const auto expectedUpdate = base + profile.scrollUpdate;
    const auto dropAddress = base + profile.rosterDropVtable + profile.rosterDropSlot;
    const auto expectedDrop = base + profile.rosterDrop;
    std::uintptr_t current = 0, update = 0, drop = 0;
    if (!base || !readLocal(slotAddress, current) || current != expected ||
        !readLocal(updateAddress, update) || update != expectedUpdate ||
        !readLocal(dropAddress, drop) || drop != expectedDrop)
    {
        return UnexpectedVtable;
    }
    static winhook::JumpBridges bridges;
    static const auto showBridge = bridges.add(+[](void* object) { instance().showRosterChrome(object); });
    static const auto updateBridge = bridges.add(+[](void* object, float elapsed) { instance().update(object, elapsed); });
    static const auto dropBridge = bridges.add(+[](void* context, std::uintptr_t position, std::uintptr_t data) {
        return instance().rosterDrop(context, position, data);
    });
    if (!showBridge || !updateBridge || !dropBridge)
    {
        return ModuleError;
    }

    const auto showBridgeTarget = &RosterRuntime::instance;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(showBridgeTarget), &self))
    {
        return ModuleError;
    }
    const std::array hooks{
        winhook::PointerHook{slotAddress, reinterpret_cast<void*>(expected), reinterpret_cast<void*>(showBridge)},
        winhook::PointerHook{updateAddress, reinterpret_cast<void*>(expectedUpdate), reinterpret_cast<void*>(updateBridge)},
        winhook::PointerHook{dropAddress, reinterpret_cast<void*>(expectedDrop), reinterpret_cast<void*>(dropBridge)}
    };
    imageBase.store(base);
    static winhook::RelativeCall scrollButtonsCall;
    const auto prepared = scrollButtonsCall.prepare(base + profile.showScrollButtonsCall,
        base + profile.showScrollButtons, reinterpret_cast<std::uintptr_t>(+[](void* object, std::uint32_t count) {
            instance().showScrollButtons(object, count);
        }));
    if (prepared != winhook::HookResult::installed)
    {
        return prepared == winhook::HookResult::mismatch ? UnexpectedVtable : ProtectionError;
    }
    const auto redirected = scrollButtonsCall.apply();
    if (redirected != winhook::HookResult::installed)
    {
        return redirected == winhook::HookResult::mismatch ? UnexpectedVtable : ProtectionError;
    }
    const auto result = winhook::installPointerHooks(hooks);
    if (result != winhook::HookResult::installed)
    {
        if (scrollButtonsCall.restore() != winhook::HookResult::installed)
        {
            return ProtectionError;
        }
        return result == winhook::HookResult::mismatch ? UnexpectedVtable : ProtectionError;
    }
    installed = true;
    return Ok;
}
RosterRuntime& RosterRuntime::instance() {
    static RosterRuntime runtime;
    return runtime;
}

DWORD RosterRuntime::install(HWND window) {
    const auto result = installHooks();
    if (result == Ok && window && !attachInput(window))
    {
        return InputError;
    }
    return result;
}
}
