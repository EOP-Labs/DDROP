#include "runtime.hpp"
#include <utility>
#include <commctrl.h>

namespace ddpatch {
void RosterRuntime::publishTargets(std::vector<ClickTarget> targets) {
    if (!gameWindow || GetWindowThreadProcessId(gameWindow, nullptr) != GetCurrentThreadId())
    {
        return;
    }
    clickTargets.swap(targets);
    targetsUpdated = GetTickCount64();
}

std::optional<MenuAction> RosterRuntime::headerAt(LPARAM data) {
    const POINT position{static_cast<short>(LOWORD(data)), static_cast<short>(HIWORD(data))};
    std::optional<MenuAction> action;
    if (GetTickCount64() - targetsUpdated < 300)
    {
        const auto hit = std::find_if(clickTargets.begin(), clickTargets.end(), [&](const ClickTarget& target) {
            return PtInRect(&target.client, position) != FALSE;
        });
        if (hit != clickTargets.end())
        {
            action = hit->action;
        }
    }
    return action;
}

std::optional<MenuAction> RosterRuntime::pointerAction(std::optional<MenuAction> target, bool right) {
    if (!right || !target)
    {
        return target;
    }
    if (target->action != Action::SelectGroup && target->action != Action::ToggleGroup)
    {
        return std::nullopt;
    }
    target->action = Action::OpenMenu;
    return target;
}

void RosterRuntime::closePopup() {
    popup = {};
}

void RosterRuntime::resetPointerPresses() {
    for (auto& press : sampledPresses)
    {
        press.cancel();
    }
    windowPresses = {};
}

bool RosterRuntime::popupKey(WPARAM key) {
    if (popup.group.empty() || popup.items.empty())
    {
        return false;
    }
    if (key == VK_ESCAPE)
    {
        closePopup();
        return true;
    }
    if (key == VK_RETURN)
    {
        if (popup.keyboardRow && popup.items[*popup.keyboardRow].action)
        {
            pendingAction = MenuAction{popup.group, *popup.items[*popup.keyboardRow].action};
        }
        return true;
    }
    if (key != VK_UP && key != VK_DOWN)
    {
        return false;
    }
    const auto count = popup.items.size();
    const auto step = key == VK_DOWN ? 1 : count - 1;
    auto row = popup.keyboardRow.value_or(key == VK_DOWN ? count - 1 : 0);
    for (std::size_t i = 0; i < count; ++i)
    {
        row = (row + step) % count;
        if (popup.items[row].action)
        {
            popup.keyboardRow = row;
            break;
        }
    }
    return true;
}

LRESULT RosterRuntime::rosterInput(HWND window, UINT message, WPARAM key, LPARAM data, UINT_PTR id) {
    if (message == WM_NCDESTROY)
    {
        RemoveWindowSubclass(window, windowInput, id);
        inputReady = false;
        gameWindow = nullptr;
    }
    if (message == WM_CANCELMODE || message == WM_KILLFOCUS || message == WM_NCDESTROY)
    {
        resetPointerPresses();
        closePopup();
    }
    if (message == WM_MOUSEWHEEL && !popup.group.empty())
    {
        closePopup();
        resetPointerPresses();
    }
    if (message == WM_KEYDOWN && popupKey(key))
    {
        return 0;
    }
    const bool right = message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK || message == WM_RBUTTONUP;
    auto& press = windowPresses[right ? 1 : 0];
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK ||
        message == WM_RBUTTONDOWN || message == WM_RBUTTONDBLCLK)
    {
        press = pointerAction(headerAt(data), right);
        if (!press && !popup.group.empty())
        {
            press = MenuAction{popup.group, Action::CloseMenu};
        }
        if (press)
        {
            sampledPresses[right ? 1 : 0].cancel();
            return 0;
        }
    }
    if ((message == WM_LBUTTONUP || message == WM_RBUTTONUP) && press)
    {
        const auto released = pointerAction(headerAt(data), right);
        if (!pendingAction && (released == press || press->action == Action::CloseMenu))
        {
            pendingAction = std::move(*press);
        }
        press.reset();
        return 0;
    }
    if (renameGroup.empty())
    {
        return DefSubclassProc(window, message, key, data);
    }
    if (message == WM_CHAR || message == WM_SYSCHAR || message == WM_KEYUP || message == WM_SYSKEYUP)
    {
        return 0;
    }
    if (message != WM_KEYDOWN && message != WM_SYSKEYDOWN)
    {
        return DefSubclassProc(window, message, key, data);
    }
    if (key == VK_RETURN || key == VK_ESCAPE)
    {
        pendingAction = MenuAction{renameGroup, key == VK_RETURN ? Action::ApplyRename : Action::CancelRename};
    }
    else if (key == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
    {
        renameText.clear();
    }
    else if (key == VK_BACK)
    {
        if (!renameText.empty())
        {
            const bool surrogate = renameText.back() >= 0xdc00 && renameText.back() <= 0xdfff;
            renameText.pop_back();
            if (surrogate && !renameText.empty() && renameText.back() >= 0xd800 && renameText.back() <= 0xdbff)
            {
                renameText.pop_back();
            }
        }
    }
    else
    {
        BYTE state[256]{};
        wchar_t characters[8]{};
        if (GetKeyboardState(state))
        {
            const auto scan = (static_cast<UINT>(data) >> 16) & 0xff;
            const int count = ToUnicodeEx(static_cast<UINT>(key), scan, state, characters,
                static_cast<int>(std::size(characters)), 4, GetKeyboardLayout(0));
            if (count > 0 && renameText.size() + static_cast<std::size_t>(count) <= 64 && characters[0] >= L' ')
            {
                renameText.append(characters, count);
            }
        }
    }
    return 0;
}

void RosterRuntime::processGroupKeys(std::uintptr_t roster) {
    constexpr std::array<int, 8> keys{VK_PRIOR, VK_NEXT, 'G', '1', '2', '3', '4', 'M'};
    static std::array<bool, keys.size()> previous{};
    std::array<bool, keys.size()> pressed{};
    bool any = false;
    for (std::size_t i = 0; i < keys.size(); ++i)
    {
        const bool down = (GetAsyncKeyState(keys[i]) & 0x8000) != 0;
        pressed[i] = down && !previous[i];
        previous[i] = down;
        any = any || pressed[i];
    }
    if (!any || !(GetAsyncKeyState(VK_CONTROL) & 0x8000) ||
        (GetAsyncKeyState(VK_MENU) & 0x8000) || (GetAsyncKeyState(VK_SHIFT) & 0x8000) ||
        !renameGroup.empty() || campaign.name.empty() || !campaign.address || !lastTownDraw || GetTickCount64() - lastTownDraw > 500)
    {
        return;
    }
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    if (foregroundPid != GetCurrentProcessId())
    {
        return;
    }

    if (pressed[0] || pressed[1])
    {
        if (!campaign.groups.empty())
        {
            campaign.activeGroup = (campaign.activeGroup + (pressed[0] ? campaign.groups.size() - 1 : 1)) % campaign.groups.size();
        }
        return;
    }
    if (pressed[7])
    {
        if (campaign.activeGroup < campaign.groups.size())
        {
            pendingAction = MenuAction{campaign.groups[campaign.activeGroup].name, Action::OpenMenu};
        }
        return;
    }
    if (pressed[2])
    {
        createGroup();
        return;
    }

    if (campaign.activeGroup >= campaign.groups.size())
    {
        return;
    }
    const auto slot = std::find(pressed.begin() + 3, pressed.begin() + 7, true);
    if (slot != pressed.begin() + 7)
    {
        assignSelectedHero(roster, static_cast<std::size_t>(slot - pressed.begin() - 3));
    }
}

void RosterRuntime::samplePointer(bool acceptsInput, const std::optional<MenuAction>& headerHover,
                                  const std::optional<MenuAction>& menuHover) {
    const auto base = imageBase.load();
    std::uintptr_t input = 0;
    readLocal(base + profile.inputContext, input);
    const auto targetOrClose = [&](const std::optional<MenuAction>& target) -> std::optional<MenuAction> {
        if (target || popup.group.empty())
        {
            return target;
        }
        return MenuAction{popup.group, Action::CloseMenu};
    };
    const std::array offsets{profile.inputLeftDown, profile.inputRightDown};
    const std::array buttons{VK_LBUTTON, VK_RBUTTON};
    const std::array click{targetOrClose(menuHover ? menuHover : headerHover),
        targetOrClose(pointerAction(headerHover, true))};
    for (std::size_t i = 0; i < buttons.size(); ++i)
    {
        std::uint8_t nativeDown = 0;
        if (input)
        {
            readLocal(input + offsets[i], nativeDown);
        }
        const bool down = nativeDown || (GetAsyncKeyState(buttons[i]) & 0x8000) != 0;
        if (!acceptsInput || windowPresses[i])
        {
            sampledPresses[i].cancel();
        }
        const auto target = acceptsInput && !windowPresses[i] ? click[i] : std::nullopt;
        if (auto action = sampledPresses[i].sample(down, target); action && !pendingAction)
        {
            pendingAction = std::move(*action);
        }
    }
}

bool RosterRuntime::attachInput(HWND window) {
    gameWindow = window;
    inputReady = SetWindowSubclass(window, windowInput, 1, reinterpret_cast<DWORD_PTR>(this)) != FALSE;
    return inputReady;
}

LRESULT CALLBACK RosterRuntime::windowInput(HWND window, UINT message, WPARAM key, LPARAM data,
                                           UINT_PTR id, DWORD_PTR reference) {
    return reinterpret_cast<RosterRuntime*>(reference)->rosterInput(window, message, key, data, id);
}
}
