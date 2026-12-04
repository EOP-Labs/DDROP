#include "runtime.hpp"
#include <utility>

namespace ddpatch {
bool RosterRuntime::rowsOf(std::uintptr_t roster, std::uintptr_t& begin, std::size_t& count) {
    std::uintptr_t end = 0;
    if (!readLocal(roster + profile.beginRows, begin) || !readLocal(roster + profile.endRows, end) ||
        !begin || end < begin || (end - begin) % profile.stride != 0 ||
        end - begin > 4096 * profile.stride)
    {
        return false;
    }
    count = (end - begin) / profile.stride;
    return true;
}

bool RosterRuntime::isTownRoster(std::uintptr_t base, std::uintptr_t roster) {
    std::uintptr_t town = 0;
    return readLocal(base + profile.townGlobal, town) && town && roster == town + profile.rosterInTown;
}

std::optional<RosterDrag> RosterRuntime::rosterDrag(std::uintptr_t base, std::uintptr_t expectedData) {
    std::uintptr_t input = 0, source = 0, object = 0, data = 0;
    std::uintptr_t sourceType = 0, dataType = 0, hero = 0, entry = 0;
    std::uint32_t guid = 0, entryGuid = 0;
    if (!readLocal(base + profile.inputContext, input) || !input ||
        !readLocal(input + profile.inputDragSource, source) || source < profile.cardDragContext ||
        !readLocal(source, sourceType) || sourceType != base + profile.rosterCardDragVtable ||
        !readLocal(input + profile.inputDragObject, object) || !object ||
        !readLocal(object + profile.dragObjectData, data) || !data || (expectedData && data != expectedData) ||
        !readLocal(data, dataType) || dataType != base + profile.heroDragDataVtable ||
        !readLocal(data + profile.dragDataHero, hero) || !hero ||
        !readLocal(hero + profile.heroGuid, guid))
    {
        return std::nullopt;
    }
    const auto card = source - profile.cardDragContext;
    if (!readLocal(card + profile.cardEntry, entry) || !entry || entry + profile.entryHero != hero ||
        !readLocal(entry, entryGuid) || entryGuid != guid)
    {
        return std::nullopt;
    }
    return RosterDrag{input, card, guid};
}

bool RosterRuntime::rosterContainsCard(std::uintptr_t roster, std::uintptr_t card) {
    std::uintptr_t rows = 0;
    std::size_t count = 0;
    if (!rowsOf(roster, rows, count) || count > maxRows)
    {
        return false;
    }
    for (std::size_t i = 0; i < count; ++i)
    {
        std::uintptr_t candidate = 0;
        if (readLocal(rows + i * profile.stride, candidate) && candidate == card)
        {
            return true;
        }
    }
    return false;
}

bool RosterRuntime::readRowGuids(std::span<const Row> rows, std::span<std::uint32_t> guids) {
    for (std::size_t i = 0; i < rows.size(); ++i)
    {
        const auto card = field<std::uintptr_t>(rows[i], 0);
        std::uintptr_t entry = 0;
        if (!card || !readLocal(card + profile.cardEntry, entry) || !readLocal(entry, guids[i]))
        {
            return false;
        }
    }
    return true;
}

std::optional<CampaignRosterRange> RosterRuntime::campaignRosterRange(std::uintptr_t campaignAddress) {
    CampaignRosterRange range{};
    if (!campaignAddress || !readLocal(campaignAddress + profile.campaignRosterBegin, range.begin) ||
        !readLocal(campaignAddress + profile.campaignRosterEnd, range.end) || range.end < range.begin ||
        (range.end - range.begin) % sizeof(std::uintptr_t) ||
        range.end - range.begin > 4096 * sizeof(std::uintptr_t))
    {
        return std::nullopt;
    }
    return range;
}

std::optional<std::vector<ddgroups::HeroStatus>> RosterRuntime::readCampaignHeroes(std::uintptr_t campaignAddress) {
    const auto range = campaignRosterRange(campaignAddress);
    if (!range)
    {
        return std::nullopt;
    }
    std::vector<ddgroups::HeroStatus> heroes;
    heroes.reserve((range->end - range->begin) / sizeof(std::uintptr_t));
    for (auto at = range->begin; at < range->end; at += sizeof(std::uintptr_t))
    {
        std::uintptr_t entry = 0;
        ddgroups::HeroStatus hero{};
        if (!readLocal(at, entry) || !entry || !readLocal(entry, hero.guid) ||
            !readLocal(entry + profile.entryStatus, hero.status))
        {
            return std::nullopt;
        }
        heroes.push_back(hero);
    }
    if (campaignRosterRange(campaignAddress) != range)
    {
        return std::nullopt;
    }
    return heroes;
}

std::optional<std::uint32_t> RosterRuntime::selectedHero(std::uintptr_t roster) {
    std::uintptr_t begin = 0, card = 0, entry = 0;
    std::size_t count = 0;
    int index = -1;
    std::uint32_t guid = 0;
    if (!rowsOf(roster, begin, count) || !readLocal(roster + profile.selectedIndex, index) ||
        index < 0 || static_cast<std::size_t>(index) >= count ||
        !readLocal(begin + static_cast<std::size_t>(index) * profile.stride, card) || !card ||
        !readLocal(card + profile.cardEntry, entry) || !readLocal(entry, guid))
    {
        return std::nullopt;
    }
    return guid;
}

bool RosterRuntime::campaignContainsHero(std::uintptr_t campaignAddress, std::uint32_t guid) {
    const auto range = campaignRosterRange(campaignAddress);
    if (!range)
    {
        return false;
    }
    for (auto at = range->begin; at < range->end; at += sizeof(std::uintptr_t))
    {
        std::uintptr_t entry = 0;
        std::uint32_t current = 0, status = 0;
        if (readLocal(at, entry) && readLocal(entry, current) && current == guid &&
            readLocal(entry + profile.entryStatus, status))
        {
            return status != ddgroups::deadStatus;
        }
    }
    return false;
}
}
