#include "runtime.hpp"
#include <utility>
#include <iterator>

namespace ddpatch {
std::uint64_t RosterRuntime::rosterDrop(void* context, std::uintptr_t position, std::uintptr_t data) {
    const auto base = imageBase.load();
    using Drop = std::uint64_t(*)(void*, std::uintptr_t, std::uintptr_t);
    const auto original = reinterpret_cast<Drop>(base + profile.rosterDrop);
    const auto roster = reinterpret_cast<std::uintptr_t>(context) - profile.rosterDropContext;
    if (!isTownRoster(base, roster))
    {
        return original(context, position, data);
    }

    const auto drag = campaign.groups.empty() ? std::nullopt : rosterDrag(base, data);
    if (!drag || !rosterContainsCard(roster, drag->card))
    {
        if (!campaign.groups.empty())
        {
            restoreProjection(roster);
        }
        return original(context, position, data);
    }

    if (pendingDrop || dropFrame.roster != roster || dropFrame.campaign != campaign.address ||
        dropFrame.targets.empty() || GetTickCount64() - dropFrame.time >= 350)
    {
        return 0;
    }
    std::uint64_t widgetId = 0;
    readLocal(drag->input + profile.inputDropTargetId, widgetId);
    auto target = std::find_if(dropFrame.targets.begin(), dropFrame.targets.end(),
        [&](const DropTarget& t) { return t.widgetId == widgetId; });
    Point point{};
    if (target == dropFrame.targets.end() && readLocal(position, point))
    {
        const auto fallback = std::find_if(dropFrame.targets.rbegin(), dropFrame.targets.rend(), [&](const DropTarget& t) {
            const auto& box = t.bounds;
            return ddpatch::hitBand(point.x, point.y, box.topLeft.x, box.topLeft.y, box.size.x, box.size.y);
        });
        if (fallback != dropFrame.targets.rend())
        {
            target = std::prev(fallback.base());
        }
    }
    if (target != dropFrame.targets.end())
    {
        pendingDrop = GroupDropRequest{campaign.address, target->group, drag->guid, target->anchor};
    }
    return 0;
}
}
