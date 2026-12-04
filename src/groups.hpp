#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace ddgroups {
using Slot = std::optional<std::uint32_t>;
struct Group {
    std::wstring name;
    std::array<Slot, 4> slots{};
    bool operator==(const Group&) const = default;
};
using Groups = std::vector<Group>;

std::optional<Groups> load(const std::filesystem::path& path);
bool save(const std::filesystem::path& path, const Groups& groups);
std::filesystem::path directory();
bool assign(Groups& groups, std::size_t group, std::size_t slot, std::uint32_t guid);
enum class GroupDrop { assigned, alreadyMember, full, invalidGroup, missingAnchor };
struct DropAnchor {
    std::uint32_t guid;
    bool after;
};
GroupDrop assignFirstFree(Groups& groups, std::size_t group, std::uint32_t guid);
GroupDrop placeRelative(Groups& groups, std::size_t group, std::uint32_t guid, DropAnchor anchor);
std::optional<std::size_t> createNumberedGroup(Groups& groups);
bool rename(Groups& groups, std::size_t group, std::wstring name);
bool removeMember(Group& group, std::uint32_t guid);
bool removeFromGroups(Groups& groups, std::uint32_t guid);
inline constexpr std::uint32_t deadStatus = 3;
struct HeroStatus { std::uint32_t guid; std::uint32_t status; };
bool removeDeadMembers(Groups& groups, std::span<const HeroStatus> roster);
}
