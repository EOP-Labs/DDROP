#include "groups.hpp"
#include "text_encoding.hpp"
#include <windows.h>
#include <algorithm>

#include <fstream>
#include <iomanip>
#include <iterator>
#include <utility>

namespace ddgroups {
namespace fs = std::filesystem;
std::optional<Groups> load(const fs::path& path) {
    std::error_code error;
    if (!fs::exists(path, error) && !error)
    {
        return Groups{};
    }
    std::ifstream file(path, std::ios::binary);
    std::string version;
    if (!(file >> version) || version != "DDGROUPS1")
    {
        return std::nullopt;
    }
    Groups groups;
    while (file >> std::ws && file.peek() != EOF)
    {
        std::string name;
        Group group;
        if (!(file >> std::quoted(name)) || name.empty() || name.size() > 256 || groups.size() >= 256)
        {
            return std::nullopt;
        }
        group.name = widen(name);
        for (auto& slot : group.slots)
        {
            long long value;
            if (!(file >> value) || value < -1 || value > UINT32_MAX)
            {
                return std::nullopt;
            }
            if (value >= 0)
            {
                slot = static_cast<std::uint32_t>(value);
            }
        }
        groups.push_back(std::move(group));
    }
    return file.bad() ? std::nullopt : std::optional(std::move(groups));
}

bool save(const fs::path& path, const Groups& groups) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error)
    {
        return false;
    }
    fs::path temporary = path;
    temporary += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    file << "DDGROUPS1\n";
    for (const auto& group : groups)
    {
        file << std::quoted(narrow(group.name));
        for (const auto& slot : group.slots)
        {
            file << ' ' << (slot ? static_cast<long long>(*slot) : -1LL);
        }
        file << '\n';
    }
    file.close();
    const bool success = file && MoveFileExW(temporary.c_str(), path.c_str(),
                                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!success)
    {
        fs::remove(temporary, error);
    }
    return success;
}

fs::path directory() {
    wchar_t path[4096]{};
    const auto length = GetEnvironmentVariableW(L"LOCALAPPDATA", path, static_cast<DWORD>(std::size(path)));
    if (!length || length >= std::size(path))
    {
        return {};
    }
    return fs::path(path) / L"DarkestRosterGroups";
}

bool assign(Groups& groups, std::size_t group, std::size_t slot, std::uint32_t guid) {
    if (group >= groups.size() || slot >= groups[group].slots.size())
    {
        return false;
    }
    for (auto& item : groups)
    {
        for (auto& member : item.slots)
        {
            if (member == guid)
            {
                member.reset();
            }
        }
    }
    groups[group].slots[slot] = guid;
    return true;
}

GroupDrop assignFirstFree(Groups& groups, std::size_t group, std::uint32_t guid) {
    if (group >= groups.size())
    {
        return GroupDrop::invalidGroup;
    }
    const auto& slots = groups[group].slots;
    if (std::find(slots.begin(), slots.end(), guid) != slots.end())
    {
        return GroupDrop::alreadyMember;
    }
    const auto free = std::find(slots.begin(), slots.end(), std::nullopt);
    if (free == slots.end())
    {
        return GroupDrop::full;
    }
    assign(groups, group, static_cast<std::size_t>(free - slots.begin()), guid);
    return GroupDrop::assigned;
}

GroupDrop placeRelative(Groups& groups, std::size_t group, std::uint32_t guid, DropAnchor anchor) {
    if (group >= groups.size())
    {
        return GroupDrop::invalidGroup;
    }
    auto& target = groups[group];
    const auto found = std::find(target.slots.begin(), target.slots.end(), anchor.guid);
    if (found == target.slots.end())
    {
        return GroupDrop::missingAnchor;
    }
    if (guid == anchor.guid)
    {
        return GroupDrop::alreadyMember;
    }

    auto slots = target.slots;
    if (std::find(slots.begin(), slots.end(), guid) == slots.end())
    {
        const auto boundary = static_cast<int>(found - target.slots.begin()) + (anchor.after ? 1 : 0);
        auto free = slots.end();
        auto bestDistance = static_cast<int>(slots.size());
        for (auto it = slots.begin(); it != slots.end(); ++it)
        {
            if (*it)
            {
                continue;
            }
            const auto index = static_cast<int>(it - slots.begin());
            const int distance = index < boundary ? boundary - index - 1 : index - boundary;
            if (distance < bestDistance)
            {
                free = it;
                bestDistance = distance;
            }
        }
        if (free == slots.end())
        {
            return GroupDrop::full;
        }
        *free = guid;
    }

    std::vector<std::uint32_t> ordered;
    ordered.reserve(slots.size());
    for (const auto member : target.slots)
    {
        if (member && *member != guid)
        {
            ordered.push_back(*member);
        }
    }
    const auto neighbor = std::find(ordered.begin(), ordered.end(), anchor.guid);
    ordered.insert(neighbor + (anchor.after ? 1 : 0), guid);
    auto next = ordered.begin();
    for (auto& slot : slots)
    {
        if (slot)
        {
            slot = next != ordered.end() ? Slot{*next++} : std::nullopt;
        }
    }
    if (slots == target.slots)
    {
        return GroupDrop::alreadyMember;
    }

    for (auto& item : groups)
    {
        if (&item != &target)
        {
            removeMember(item, guid);
        }
    }
    target.slots = slots;
    return GroupDrop::assigned;
}

std::optional<std::size_t> createNumberedGroup(Groups& groups) {
    if (groups.size() >= 256)
    {
        return std::nullopt;
    }
    for (std::size_t number = 1; number <= groups.size() + 1; ++number)
    {
        auto name = L"GROUP " + std::to_wstring(number);
        const auto exists = std::any_of(groups.begin(), groups.end(), [&](const Group& group) {
            return _wcsicmp(group.name.c_str(), name.c_str()) == 0;
        });
        if (!exists)
        {
            groups.push_back(Group{std::move(name)});
            return groups.size() - 1;
        }
    }
    return std::nullopt;
}

bool rename(Groups& groups, std::size_t group, std::wstring name) {
    if (group >= groups.size())
    {
        return false;
    }
    const auto first = name.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos)
    {
        return false;
    }
    name = name.substr(first, name.find_last_not_of(L" \t\r\n") - first + 1);
    if (name.size() > 64 || narrow(name).size() > 256)
    {
        return false;
    }
    for (std::size_t i = 0; i < groups.size(); ++i)
    {
        if (i != group && _wcsicmp(groups[i].name.c_str(), name.c_str()) == 0)
        {
            return false;
        }
    }
    groups[group].name = std::move(name);
    return true;
}

bool removeMember(Group& group, std::uint32_t guid) {
    bool removed = false;
    for (auto& slot : group.slots)
    {
        if (slot != guid)
        {
            continue;
        }
        slot.reset();
        removed = true;
    }
    return removed;
}

bool removeFromGroups(Groups& groups, std::uint32_t guid) {
    bool removed = false;
    for (auto& group : groups)
    {
        removed |= removeMember(group, guid);
    }
    return removed;
}

bool removeDeadMembers(Groups& groups, std::span<const HeroStatus> roster) {
    bool removed = false;
    for (const auto& hero : roster)
    {
        if (hero.status == deadStatus)
        {
            removed |= removeFromGroups(groups, hero.guid);
        }
    }
    return removed;
}
}
