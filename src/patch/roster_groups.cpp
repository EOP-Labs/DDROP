#include "runtime.hpp"
#include <utility>
#include "campaign_access.hpp"

namespace ddpatch {
bool RosterRuntime::pruneDeadMembers(ddgroups::Groups& current, std::uintptr_t campaignAddress) {
    if (current.empty())
    {
        return false;
    }
    const auto heroes = readCampaignHeroes(campaignAddress);
    return heroes && ddgroups::removeDeadMembers(current, *heroes);
}

void RosterRuntime::resetCampaign() {
    campaign = {};
    lastTownDraw = 0;
    previousSelectedHero.reset();
    previousRosterDrag.reset();
    resetPointerPresses();
    closePopup();
    pendingDrop.reset();
    dropFrame = {};
    pendingAction.reset();
    renameGroup.clear();
    renameText.clear();
}

void RosterRuntime::refreshGroups(std::uintptr_t base) {
    CampaignIdentity identity;
    if (readCampaign(profile, base, readLocalBytes, identity) != CampaignReadStatus::ready)
    {
        if (campaign.address)
        {
            resetCampaign();
        }
        return;
    }
    const auto now = GetTickCount64();
    if (campaign.name == identity.name && campaign.address == identity.address)
    {
        if (now < campaign.nextRead)
        {
            return;
        }
    }
    else
    {
        resetCampaign();
        campaign.name = std::move(identity.name);
        campaign.address = identity.address;
    }
    campaign.nextRead = now + 750;
    const auto file = groupFile();
    campaign.groups = file.empty() ? ddgroups::Groups{} : ddgroups::load(file).value_or(ddgroups::Groups{});
    if (pruneDeadMembers(campaign.groups, campaign.address))
    {
        ddgroups::save(file, campaign.groups);
    }
    campaign.activeGroup = campaign.groups.empty() ? 0 : std::min(campaign.activeGroup, campaign.groups.size() - 1);
}

void RosterRuntime::showEditFeedback(std::string message) {
    campaign.feedback = std::move(message);
    campaign.feedbackUntil = GetTickCount64() + 2200;
}

std::filesystem::path RosterRuntime::groupFile() const {
    const auto directory = ddgroups::directory();
    return directory.empty() ? std::filesystem::path{} : directory / (campaign.name + L".groups");
}

std::optional<RosterRuntime::GroupEdit> RosterRuntime::beginGroupEdit() {
    if (campaign.name.empty() || !campaign.address)
    {
        return std::nullopt;
    }
    auto file = groupFile();
    if (file.empty())
    {
        showEditFeedback("SAVE FAILED");
        return std::nullopt;
    }
    auto latest = ddgroups::load(file);
    if (!latest)
    {
        showEditFeedback("GROUP FILE ERROR");
        return std::nullopt;
    }
    pruneDeadMembers(*latest, campaign.address);
    return GroupEdit{std::move(file), std::move(*latest)};
}

bool RosterRuntime::commitGroupEdit(GroupEdit edit, std::size_t activeGroup) {
    if (!ddgroups::save(edit.file, edit.groups))
    {
        showEditFeedback("SAVE FAILED");
        return false;
    }
    campaign.groups = std::move(edit.groups);
    campaign.activeGroup = campaign.groups.empty() ? 0 : std::min(activeGroup, campaign.groups.size() - 1);
    return true;
}

void RosterRuntime::createGroup() {
    auto edit = beginGroupEdit();
    if (!edit)
    {
        return;
    }
    const auto created = ddgroups::createNumberedGroup(edit->groups);
    if (!created)
    {
        showEditFeedback("GROUP LIMIT");
        return;
    }
    if (!commitGroupEdit(std::move(*edit), *created))
    {
        return;
    }
    showEditFeedback("CREATED");
}

void RosterRuntime::processGroupDrop(std::uintptr_t roster) {
    const auto request = std::exchange(pendingDrop, std::nullopt);
    if (!request || campaign.name.empty() || request->campaign != campaign.address ||
        !campaignContainsHero(campaign.address, request->guid))
    {
        return;
    }
    if (!request->group && request->anchor)
    {
        processUngroupedMove(roster, request->guid, *request->anchor);
        return;
    }
    if (request->group)
    {
        const auto group = std::find_if(campaign.groups.begin(), campaign.groups.end(), [&](const ddgroups::Group& candidate) {
            return candidate.name == *request->group;
        });
        if (group == campaign.groups.end())
        {
            return;
        }
        campaign.activeGroup = static_cast<std::size_t>(group - campaign.groups.begin());
    }
    auto edit = beginGroupEdit();
    if (!edit)
    {
        return;
    }
    auto& latest = edit->groups;
    auto nextActive = campaign.activeGroup;
    if (request->group)
    {
        const auto target = std::find_if(latest.begin(), latest.end(), [&](const ddgroups::Group& candidate) {
            return candidate.name == *request->group;
        });
        if (target == latest.end())
        {
            campaign.nextRead = 0;
            return;
        }
        nextActive = static_cast<std::size_t>(target - latest.begin());
        const auto result = request->anchor
            ? ddgroups::placeRelative(latest, nextActive, request->guid, *request->anchor)
            : ddgroups::assignFirstFree(latest, nextActive, request->guid);
        if (result == ddgroups::GroupDrop::full)
        {
            showEditFeedback("GROUP IS FULL");
            return;
        }
        if (result != ddgroups::GroupDrop::assigned)
        {
            return;
        }
    }
    else if (!ddgroups::removeFromGroups(latest, request->guid))
    {
        return;
    }
    commitGroupEdit(std::move(*edit), nextActive);
}

void RosterRuntime::assignSelectedHero(std::uintptr_t roster, std::size_t slot) {
    const auto groupName = campaign.groups[campaign.activeGroup].name;
    auto edit = beginGroupEdit();
    if (!edit)
    {
        return;
    }
    auto& latest = edit->groups;
    const auto group = std::find_if(latest.begin(), latest.end(), [&](const ddgroups::Group& item) {
        return item.name == groupName;
    });
    if (group == latest.end())
    {
        campaign.nextRead = 0;
        return;
    }
    const auto guid = selectedHero(roster);
    if (!guid)
    {
        showEditFeedback("SELECT A HERO");
        return;
    }
    const auto index = static_cast<std::size_t>(group - latest.begin());
    if (!campaignContainsHero(campaign.address, *guid) || !ddgroups::assign(latest, index, slot, *guid))
    {
        return;
    }
    if (commitGroupEdit(std::move(*edit), index))
    {
        showEditFeedback("SAVED");
    }
}

void RosterRuntime::processMenu() {
    if (!pendingAction)
    {
        return;
    }
    auto action = std::move(*pendingAction);
    pendingAction.reset();
    closePopup();
    if (action.action == Action::CloseMenu)
    {
        return;
    }
    if (action.action == Action::AddGroup)
    {
        createGroup();
        return;
    }
    if (campaign.name.empty() || !campaign.address)
    {
        renameGroup.clear();
        return;
    }
    const auto selected = std::find_if(campaign.groups.begin(), campaign.groups.end(), [&](const ddgroups::Group& group) {
        return group.name == action.group;
    });
    if (selected == campaign.groups.end())
    {
        renameGroup.clear();
        return;
    }
    if (action.action != Action::ToggleGroup)
    {
        campaign.activeGroup = static_cast<std::size_t>(selected - campaign.groups.begin());
    }
    switch (action.action)
    {
    case Action::SelectGroup: return;
    case Action::OpenMenu: {
        const bool collapsed = std::find(campaign.collapsed.begin(), campaign.collapsed.end(), action.group) != campaign.collapsed.end();
        renameGroup.clear();
        popup = {std::move(action.group), {{"Rename", Action::Rename},
            {collapsed ? "Expand" : "Collapse", Action::Collapse},
            {"Delete Group", Action::AskDelete}}, {}};
        return;
    }
    case Action::AskDelete:
        popup = {std::move(action.group), {{"Delete this group?", {}}, {"Cancel", Action::CloseMenu},
            {"Delete", Action::ConfirmDelete}}, 1};
        return;
    case Action::ToggleGroup:
    case Action::Collapse: {
        const auto found = std::find(campaign.collapsed.begin(), campaign.collapsed.end(), action.group);
        if (found == campaign.collapsed.end())
        {
            campaign.collapsed.push_back(action.group);
        }
        else
        {
            campaign.collapsed.erase(found);
        }
        return;
    }
    case Action::Rename:
        if (!inputReady)
        {
            showEditFeedback("INPUT UNAVAILABLE");
            return;
        }
        renameGroup = action.group;
        renameText = action.group;
        return;
    case Action::CancelRename: renameGroup.clear(); renameText.clear(); return;
    default: break;
    }

    auto edit = beginGroupEdit();
    if (!edit)
    {
        return;
    }
    auto& latest = edit->groups;
    const auto item = std::find_if(latest.begin(), latest.end(), [&](const ddgroups::Group& group) {
        return group.name == action.group;
    });
    if (item == latest.end())
    {
        campaign.nextRead = 0;
        return;
    }
    const auto index = static_cast<std::size_t>(item - latest.begin());
    if (action.action == Action::ConfirmDelete)
    {
        latest.erase(item);
    }
    else if (action.action == Action::ApplyRename)
    {
        if (!ddgroups::rename(latest, index, renameText))
        {
            showEditFeedback("INVALID OR DUPLICATE NAME");
            return;
        }
    }
    else
    {
        return;
    }
    if (!commitGroupEdit(std::move(*edit), index))
    {
        return;
    }

    const auto folded = std::find(campaign.collapsed.begin(), campaign.collapsed.end(), action.group);
    if (folded != campaign.collapsed.end())
    {
        if (action.action == Action::ConfirmDelete)
        {
            campaign.collapsed.erase(folded);
        }
        else if (action.action == Action::ApplyRename)
        {
            *folded = campaign.groups[index].name;
        }
    }
    renameGroup.clear();
    renameText.clear();
    showEditFeedback("SAVED");
}
}
