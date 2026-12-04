#pragma once

#include "build_profile.hpp"
#include "layout.hpp"
#include "patch_version.hpp"

#include <windows.h>
#include <array>
#include <atomic>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace ddpatch {
inline constexpr std::size_t maxRows = 512;
inline constexpr float addGroupHeightRatio = 0.50f;
using Row = std::array<std::byte, 0x40>;

enum class Action {
    AddGroup, SelectGroup, OpenMenu, CloseMenu, Rename, ToggleGroup, Collapse, AskDelete, ConfirmDelete, ApplyRename, CancelRename
};
struct DrawHeader {
    std::size_t beforeRow;
    std::string name;
    std::wstring group;
    Action action;
    bool collapsed{};
    bool active{};
};
struct MenuAction {
    std::wstring group;
    Action action;
    bool operator==(const MenuAction&) const = default;
};
struct DropTarget {
    std::uint64_t widgetId;
    ddpatch::Bounds bounds;
    std::optional<std::wstring> group;
    std::optional<ddgroups::DropAnchor> anchor;
};
struct DropFrame {
    std::uintptr_t roster{};
    std::uintptr_t campaign{};
    ULONGLONG time{};
    std::vector<DropTarget> targets;
};
struct GroupDropRequest {
    std::uintptr_t campaign;
    std::optional<std::wstring> group;
    std::uint32_t guid;
    std::optional<ddgroups::DropAnchor> anchor;
};
struct VisibleCard {
    std::size_t row;
    std::optional<std::size_t> group;
    std::uint32_t guid;
};
struct Projection {
    std::uintptr_t roster{};
    std::uintptr_t begin{};
    std::vector<std::size_t> order;
    std::vector<std::uintptr_t> cards;
    std::vector<float> shifts;
    std::vector<std::array<float, 2>> hiddenPositions;
    std::vector<DrawHeader> headers;
    std::vector<VisibleCard> visibleCards;
    float height{};
    float ungroupedGap{};
    float scrollLimit{};
    std::size_t visibleRows{};
};

struct RosterDragScroll {
    std::uintptr_t roster;
    std::uintptr_t campaign;
    bool operator==(const RosterDragScroll&) const = default;
};
struct PopupItem {
    std::string label;
    std::optional<Action> action;
};
struct GroupPopup {
    std::wstring group;
    std::vector<PopupItem> items;
    std::optional<std::size_t> keyboardRow;
};
struct ClickTarget { RECT client; MenuAction action; };
struct CampaignRosterRange {
    std::uintptr_t begin, end;
    bool operator==(const CampaignRosterRange&) const = default;
};

struct RosterDrag {
    std::uintptr_t input;
    std::uintptr_t card;
    std::uint32_t guid;
};


enum InstallResult : DWORD { Ok, UnsupportedImage, UnexpectedVtable, ProtectionError, ModuleError, InputError };

struct CampaignState {
    std::wstring name;
    std::uintptr_t address{};
    ddgroups::Groups groups;
    ULONGLONG nextRead{};
    std::size_t activeGroup{};
    std::string feedback;
    ULONGLONG feedbackUntil{};
    std::vector<std::wstring> collapsed;
};

inline bool readLocalBytes(std::uintptr_t address, void* value, std::size_t size) {
    SIZE_T bytes = 0;
    return address && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                        value, size, &bytes) && bytes == size;
}

template<class T> bool readLocal(std::uintptr_t address, T& value) {
    return readLocalBytes(address, &value, sizeof(value));
}

template<class T> T field(const Row& row, std::size_t offset) {
    T value{};
    std::memcpy(&value, row.data() + offset, sizeof(value));
    return value;
}

template<class T> void setField(Row& row, std::size_t offset, T value) {
    std::memcpy(row.data() + offset, &value, sizeof(value));
}


class RosterRuntime {
public:
    static RosterRuntime& instance();
    DWORD install(HWND window);

private:
    InstallResult installHooks();
    bool attachInput(HWND window);
    static LRESULT CALLBACK windowInput(HWND window, UINT message, WPARAM key, LPARAM data, UINT_PTR id, DWORD_PTR reference);
    LRESULT rosterInput(HWND window, UINT message, WPARAM key, LPARAM data, UINT_PTR id);
    std::optional<MenuAction> headerAt(LPARAM data);
    static std::optional<MenuAction> pointerAction(std::optional<MenuAction> target, bool right);
    void publishTargets(std::vector<ClickTarget> targets);
    void closePopup();
    void resetPointerPresses();
    bool popupKey(WPARAM key);
    void samplePointer(bool acceptsInput, const std::optional<MenuAction>& headerHover,
                       const std::optional<MenuAction>& menuHover);
    void processGroupKeys(std::uintptr_t roster);

    bool rowsOf(std::uintptr_t roster, std::uintptr_t& begin, std::size_t& count);
    bool isTownRoster(std::uintptr_t base, std::uintptr_t roster);
    std::optional<RosterDrag> rosterDrag(std::uintptr_t base, std::uintptr_t expectedData = 0);
    bool rosterContainsCard(std::uintptr_t roster, std::uintptr_t card);
    bool readRowGuids(std::span<const Row> rows, std::span<std::uint32_t> guids);
    std::optional<CampaignRosterRange> campaignRosterRange(std::uintptr_t campaignAddress);
    bool campaignContainsHero(std::uintptr_t campaignAddress, std::uint32_t guid);
    std::optional<std::vector<ddgroups::HeroStatus>> readCampaignHeroes(std::uintptr_t campaignAddress);
    std::optional<std::uint32_t> selectedHero(std::uintptr_t roster);

    void refreshGroups(std::uintptr_t base);
    void resetCampaign();
    bool pruneDeadMembers(ddgroups::Groups& current, std::uintptr_t campaignAddress);
    void showEditFeedback(std::string message);
    struct GroupEdit {
        std::filesystem::path file;
        ddgroups::Groups groups;
    };
    std::filesystem::path groupFile() const;
    std::optional<GroupEdit> beginGroupEdit();
    bool commitGroupEdit(GroupEdit edit, std::size_t activeGroup);
    void assignSelectedHero(std::uintptr_t roster, std::size_t slot);
    void createGroup();
    void processGroupDrop(std::uintptr_t roster);
    void processMenu();
    void processUngroupedMove(std::uintptr_t roster, std::uint32_t guid, ddgroups::DropAnchor anchor);

    void update(void* object, float elapsed);
    void showScrollButtons(void* object, std::uint32_t nativeCount);
    void showRosterChrome(void* roster);
    std::uint64_t rosterDrop(void* context, std::uintptr_t position, std::uintptr_t data);
    void remapSelection(std::uintptr_t roster, std::span<const std::size_t> order);
    void restoreProjection(std::uintptr_t roster);
    void applyProjection(std::uintptr_t roster, float height, float controlsHeight, float pitch, float viewportHeight);

    std::optional<Point> uiMouse(std::uintptr_t base, Point windowPoint);
    std::optional<ClientProjection> clientProjection(std::uintptr_t base);
    void drawLabel(std::uintptr_t base, Point position, const std::string& label, std::uint32_t color);
    void drawSolid(std::uintptr_t base, Bounds box, std::uint32_t argb);
    void registerGroupDrop(std::uintptr_t base, std::uintptr_t roster, const DropTarget& target);
    void drawCardDropTargets(std::uintptr_t base, std::uintptr_t roster, const Row* rows, Bounds viewport,
                            float topInset, float rowHeight, float scroll, std::uint32_t guid, bool sourceGrouped, Point cursor);
    void drawHeader(std::uintptr_t base, std::uintptr_t roster);

    BuildProfile profile{};
    std::atomic<std::uintptr_t> imageBase{};
    bool installed{};
    CampaignState campaign;
    Projection projected;
    DropFrame dropFrame;
    std::optional<GroupDropRequest> pendingDrop;
    std::optional<RosterDragScroll> previousRosterDrag;
    ULONGLONG lastTownDraw{};
    std::optional<std::uint32_t> previousSelectedHero;
    GroupPopup popup;
    HWND gameWindow{};
    std::optional<MenuAction> pendingAction;
    std::wstring renameGroup, renameText;
    bool inputReady{};
    std::array<HeaderPress<MenuAction>, 2> sampledPresses;
    std::vector<ClickTarget> clickTargets;
    ULONGLONG targetsUpdated{};
    std::array<std::optional<MenuAction>, 2> windowPresses;
};
}
