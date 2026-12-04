#pragma once

#include "patch/build_profile.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace ddpatch {
struct CampaignIdentity {
    std::uintptr_t address{}, roots{}, root{};
    std::array<char, 64> rootPath{};
    std::wstring name;
    bool operator==(const CampaignIdentity&) const = default;
};

enum class CampaignReadStatus { ready, unreadableMode, multiplayer, noCampaign, unreadableProfile };

inline std::optional<std::wstring> campaignProfileName(const std::array<char, 64>& rootPath) {
    const auto terminator = std::find(rootPath.begin(), rootPath.end(), '\0');
    if (terminator == rootPath.end())
    {
        return std::nullopt;
    }
    std::string_view path(rootPath.data(), static_cast<std::size_t>(terminator - rootPath.begin()));
    const auto last = path.find_last_not_of("/\\");
    if (last == std::string_view::npos)
    {
        return std::nullopt;
    }
    path = path.substr(0, last + 1);
    const auto slash = path.find_last_of("/\\");
    const auto name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    auto suffix = name;
    if (suffix.starts_with("steam_"))
    {
        suffix.remove_prefix(6);
    }
    if (!suffix.starts_with("profile_"))
    {
        return std::nullopt;
    }
    suffix.remove_prefix(8);
    if (suffix.empty() || !std::all_of(suffix.begin(), suffix.end(), [](char c) { return c >= '0' && c <= '9'; }))
    {
        return std::nullopt;
    }
    return std::wstring(name.begin(), name.end());
}

template<class Read>
CampaignReadStatus readCampaign(const BuildProfile& profile, std::uintptr_t base, Read read,
                                CampaignIdentity& identity) {
    unsigned char network = 0;
    if (!read(base + profile.networkMode, &network, sizeof(network)))
    {
        return CampaignReadStatus::unreadableMode;
    }
    if (network)
    {
        return CampaignReadStatus::multiplayer;
    }
    if (!read(base + profile.campaign, &identity.address, sizeof(identity.address)) || !identity.address)
    {
        return CampaignReadStatus::noCampaign;
    }
    if (!read(base + profile.saveRoots, &identity.roots, sizeof(identity.roots)) || !identity.roots ||
        !read(identity.roots + profile.campaignRootSlot, &identity.root, sizeof(identity.root)) || !identity.root ||
        !read(identity.root + profile.rootName, identity.rootPath.data(), identity.rootPath.size()))
    {
        return CampaignReadStatus::unreadableProfile;
    }
    const auto name = campaignProfileName(identity.rootPath);
    if (!name)
    {
        return CampaignReadStatus::unreadableProfile;
    }
    identity.name = *name;
    return CampaignReadStatus::ready;
}
}
