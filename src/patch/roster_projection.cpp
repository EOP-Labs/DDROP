#include "runtime.hpp"
#include "text_encoding.hpp"
#include <utility>
#include <cmath>

namespace ddpatch {
using Update = void(*)(void*, float);

void RosterRuntime::remapSelection(std::uintptr_t roster, std::span<const std::size_t> order) {
    for (const auto fieldOffset : {profile.selectedIndex, profile.lastFocusedIndex, profile.pendingRemoval})
    {
        auto& index = *reinterpret_cast<int*>(roster + fieldOffset);
        index = ddpatch::remapRow(order, index);
    }
}

void RosterRuntime::restoreProjection(std::uintptr_t roster) {
    if (projected.roster != roster)
    {
        return;
    }
    Projection previous = std::move(projected);
    projected = {};
    std::uintptr_t begin = 0;
    std::size_t count = 0;
    if (!rowsOf(roster, begin, count) || count > maxRows)
    {
        return;
    }
    auto* rows = reinterpret_cast<Row*>(begin);
    bool sameOrder = count == previous.cards.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto card = field<std::uintptr_t>(rows[i], 0);
        sameOrder = sameOrder && card == previous.cards[i];
        const auto found = std::find(previous.cards.begin(), previous.cards.end(), card);
        if (found == previous.cards.end())
        {
            continue;
        }
        const auto index = static_cast<std::size_t>(found - previous.cards.begin());
        if (index >= previous.visibleRows)
        {
            const auto& native = previous.hiddenPositions[index - previous.visibleRows];
            setField(rows[i], profile.targetY, native[0]);
            setField(rows[i], profile.displayedY, native[1]);
        }
        else
        {
            const auto shift = previous.shifts[index];
            for (const auto offset : {profile.targetY, profile.displayedY})
            {
                setField(rows[i], offset, field<float>(rows[i], offset) - shift);
            }
        }
    }
    if (!sameOrder)
    {
        return;
    }
    std::array<Row, maxRows> restored{};
    std::vector<std::size_t> inverse(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        inverse[previous.order[i]] = i;
        restored[previous.order[i]] = rows[i];
        for (const auto offset : {profile.targetY, profile.displayedY})
        {
            setField(restored[previous.order[i]], offset, field<float>(rows[previous.order[i]], offset));
        }
    }
    std::copy_n(restored.begin(), count, rows);
    remapSelection(roster, inverse);
}

void RosterRuntime::processUngroupedMove(std::uintptr_t roster, std::uint32_t guid, ddgroups::DropAnchor anchor) {
    if (!campaignContainsHero(campaign.address, anchor.guid))
    {
        return;
    }
    std::uintptr_t begin = 0;
    std::size_t count = 0;
    if (!rowsOf(roster, begin, count) || count > maxRows || profile.stride != sizeof(Row))
    {
        return;
    }
    auto* rows = reinterpret_cast<Row*>(begin);
    std::array<std::uint32_t, maxRows> guidBuffer{};
    const auto guids = std::span(guidBuffer).first(count);
    if (!readRowGuids({rows, count}, guids))
    {
        return;
    }
    const auto order = ddpatch::groupOrder(guids, campaign.groups, campaign.collapsed);
    const auto move = ddpatch::ungroupedMove(guids, order, guid, anchor);
    if (!move)
    {
        return;
    }

    std::array<Row, maxRows> arranged;
    for (std::size_t i = 0; i < count; ++i)
    {
        arranged[i] = rows[(*move)[i]];
    }
    std::copy_n(arranged.begin(), count, rows);
    remapSelection(roster, *move);
    reinterpret_cast<void(*)(void*)>(imageBase.load() + profile.syncRosterOrder)(reinterpret_cast<void*>(roster));
}

void RosterRuntime::applyProjection(std::uintptr_t roster, float height, float controlsHeight, float pitch, float viewportHeight) {
    std::uintptr_t begin = 0;
    std::size_t count = 0;
    if (!rowsOf(roster, begin, count) || count == 0 || count > maxRows ||
        profile.stride != sizeof(Row))
    {
        return;
    }
    auto* rows = reinterpret_cast<Row*>(begin);
    std::array<std::uint32_t, maxRows> guidBuffer{};
    const auto guids = std::span(guidBuffer).first(count);
    if (!readRowGuids({rows, count}, guids))
    {
        return;
    }
    auto order = ddpatch::groupOrder(guids, campaign.groups, campaign.collapsed);
    Projection next;
    next.roster = roster;
    next.begin = begin;
    next.height = height;
    next.ungroupedGap = ddpatch::ungroupedGap(order, height);
    next.order = std::move(order.rows);
    next.visibleRows = order.visibleCount;
    next.cards.resize(count);
    next.shifts.resize(count);
    next.visibleCards.reserve(next.visibleRows);
    next.headers.reserve(order.headers.size());
    for (const auto boundary : order.headers)
    {
        auto title = narrow(campaign.groups[boundary.group].name);
        const bool active = boundary.group == campaign.activeGroup;
        if (active && GetTickCount64() < campaign.feedbackUntil)
        {
            title += "  " + campaign.feedback;
        }
        const auto& group = campaign.groups[boundary.group].name;
        const bool collapsed = std::find(campaign.collapsed.begin(), campaign.collapsed.end(), group) != campaign.collapsed.end();
        next.headers.push_back({boundary.beforeRow, std::move(title), group, Action::SelectGroup, collapsed, active});
        if (renameGroup == group)
        {
            next.headers.push_back({boundary.beforeRow, "  " + narrow(renameText) + "_", group, Action::Rename});
            next.headers.push_back({boundary.beforeRow, "  ENTER: SAVE / ESC: CANCEL", group, Action::CancelRename});
        }
    }

    std::array<Row, maxRows> arranged{};
    std::size_t headers = 0;
    float contentBottom = controlsHeight;
    for (std::size_t i = 0; i < count; ++i)
    {
        while (headers < next.headers.size() && next.headers[headers].beforeRow == i)
        {
            ++headers;
        }
        const auto shift = controlsHeight + static_cast<float>(headers) * height +
            (i >= order.ungroupedBegin ? next.ungroupedGap : 0.0f);
        arranged[i] = rows[next.order[i]];
        next.cards[i] = field<std::uintptr_t>(arranged[i], 0);
        next.shifts[i] = shift;
        const float target = field<float>(rows[i], profile.targetY);
        const float displayed = field<float>(rows[i], profile.displayedY);
        const bool hidden = i >= next.visibleRows;
        const auto source = next.order[i];
        const auto group = order.groupByInput[source];
        if (!hidden)
        {
            next.visibleCards.push_back({i, group, guids[source]});
            const float extent = field<float>(rows[i], profile.rowExtent);
            const float fullHeight = std::isfinite(extent) ? std::max(pitch, extent) : pitch;
            if (std::isfinite(target))
            {
                contentBottom = std::max(contentBottom, target + shift + fullHeight);
            }
        }
        if (hidden)
        {
            next.hiddenPositions.push_back({target, displayed});
        }
        const float y = hidden ? 1000000.0f + static_cast<float>(i) : target + shift;
        setField(arranged[i], profile.targetY, y);
        setField(arranged[i], profile.displayedY, hidden ? y : displayed + shift);
    }
    const auto trailing = std::count_if(next.headers.begin(), next.headers.end(), [&](const DrawHeader& header) {
        return header.beforeRow == next.visibleRows;
    });
    contentBottom += static_cast<float>(trailing) * height;
    next.scrollLimit = ddpatch::rosterScrollLimit(contentBottom, viewportHeight);
    remapSelection(roster, next.order);
    std::copy_n(arranged.begin(), count, rows);
    projected = std::move(next);
}

void RosterRuntime::update(void* object, float elapsed) {
    const auto base = imageBase.load();
    const auto roster = reinterpret_cast<std::uintptr_t>(object);
    const auto original = reinterpret_cast<Update>(base + profile.scrollUpdate);
    restoreProjection(roster);
    if (!isTownRoster(base, roster))
    {
        original(object, elapsed);
        return;
    }
    if (!popup.group.empty() && GetTickCount64() - lastTownDraw > 500)
    {
        closePopup();
    }
    refreshGroups(base);
    const bool finishingDrop = pendingDrop && pendingDrop->campaign == campaign.address;
    processGroupDrop(roster);
    processMenu();
    processGroupKeys(roster);
    float pitch = 0;
    if (campaign.name.empty() || !campaign.address ||
        !readLocal(base + profile.rowHeight, pitch) || !std::isfinite(pitch) || !(pitch > 0))
    {
        previousRosterDrag.reset();
        original(object, elapsed);
        return;
    }

    const auto height = pitch * 0.35f;
    const auto controlsHeight = pitch * addGroupHeightRatio;
    auto& visible = *reinterpret_cast<std::uint32_t*>(base + profile.visibleRows);
    const auto originalVisible = visible;
    int oldFocusIndex = -1;
    float oldDisplayed = 0;
    auto& scrollTarget = *reinterpret_cast<float*>(roster + profile.scrollOffset);
    auto& scrollDisplayed = *reinterpret_cast<float*>(roster + profile.displayedScroll);
    const float oldTarget = scrollTarget;
    readLocal(roster + profile.lastFocusedIndex, oldFocusIndex);
    const bool hadScroll = readLocal(roster + profile.displayedScroll, oldDisplayed) && std::isfinite(oldDisplayed);
    const auto possibleHeaders = campaign.groups.size() + (renameGroup.empty() ? 0 : 2);
    const float extra = controlsHeight + height * static_cast<float>(possibleHeaders + (campaign.groups.empty() ? 0 : 1));
    const auto reservedRows = static_cast<std::uint32_t>(std::ceil(extra / pitch));
    if (originalVisible > 1)
    {
        visible = originalVisible - std::min(reservedRows, originalVisible - 1);
    }
    const RosterDragScroll currentRoster{roster, campaign.address};
    const auto drag = campaign.groups.empty() ? std::nullopt : rosterDrag(base);
    const bool dragging = drag && rosterContainsCard(roster, drag->card);
    const bool preserveDragScroll = dragging || finishingDrop || previousRosterDrag == currentRoster;
    previousRosterDrag = dragging ? std::optional(currentRoster) : std::nullopt;
    if (preserveDragScroll)
    {
        *reinterpret_cast<std::uint8_t*>(roster + profile.insertionPreview) = 0;
    }
    original(object, elapsed);
    visible = originalVisible;
    int newFocusIndex = -1;
    readLocal(roster + profile.lastFocusedIndex, newFocusIndex);
    const auto guid = selectedHero(roster);
    const bool focusChanged = oldFocusIndex != newFocusIndex ||
        (previousSelectedHero && guid != previousSelectedHero);
    previousSelectedHero = guid;
    const float viewportHeight = static_cast<float>(originalVisible) * pitch;
    applyProjection(roster, height, controlsHeight, pitch, viewportHeight);
    if (projected.roster != roster)
    {
        return;
    }
    const auto limit = projected.scrollLimit;
    int selected = -1;
    if (preserveDragScroll && hadScroll && std::isfinite(oldTarget))
    {
        const auto position = ddpatch::advanceScroll({oldTarget, oldDisplayed}, limit, elapsed);
        scrollTarget = position.target;
        scrollDisplayed = position.displayed;
    }
    else if (hadScroll && focusChanged && guid && originalVisible &&
             readLocal(roster + profile.selectedIndex, selected) && selected >= 0 &&
             static_cast<std::size_t>(selected) < projected.visibleRows)
    {
        float top = 0;
        const auto row = projected.begin + static_cast<std::size_t>(selected) * profile.stride;
        if (readLocal(row + profile.targetY, top) && std::isfinite(top))
        {
            scrollDisplayed = std::clamp(oldDisplayed, 0.0f, limit);
            scrollTarget = ddpatch::scrollToRow(
                oldDisplayed, top - controlsHeight, pitch, viewportHeight - controlsHeight, limit);
        }
    }
    if (!preserveDragScroll && reservedRows >= originalVisible && !focusChanged && hadScroll && std::isfinite(oldTarget) &&
        oldTarget > scrollTarget && limit > scrollTarget)
    {
        const auto position = ddpatch::advanceScroll({oldTarget, oldDisplayed}, limit, elapsed);
        scrollTarget = position.target;
        scrollDisplayed = position.displayed;
    }
    scrollTarget = std::clamp(scrollTarget, 0.0f, limit);
    scrollDisplayed = std::clamp(scrollDisplayed, 0.0f, limit);
}

void RosterRuntime::showScrollButtons(void* object, std::uint32_t nativeCount) {
    const auto base = imageBase.load();
    const auto original = reinterpret_cast<void(*)(void*, std::uint32_t)>(base + profile.showScrollButtons);
    const auto roster = reinterpret_cast<std::uintptr_t>(object);
    if (projected.roster != roster || !isTownRoster(base, roster))
    {
        original(object, nativeCount);
        return;
    }
    const auto viewportRows = *reinterpret_cast<const std::uint32_t*>(base + profile.visibleRows);
    if (projected.scrollLimit <= 0)
    {
        original(object, viewportRows);
        return;
    }

    const float pitch = *reinterpret_cast<const float*>(base + profile.rowHeight);
    auto& target = *reinterpret_cast<float*>(roster + profile.scrollOffset);
    const float saved = target;
    const float buttonOffset = ddpatch::nativeScrollButtonOffset(saved, projected.scrollLimit, pitch);
    target = buttonOffset;
    original(object, viewportRows + 2);
    target = saved + (target - buttonOffset);
}
}
