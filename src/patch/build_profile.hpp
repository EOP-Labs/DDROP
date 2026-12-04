#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace ddpatch {
struct BuildProfile {
    std::array<unsigned char, 32> sha256;
    std::uintptr_t townGlobal;
    std::uintptr_t rosterVtable;
    std::uintptr_t showRosterChrome;
    std::uintptr_t scrollUpdate;
    std::uintptr_t showScrollButtons;
    std::uintptr_t showScrollButtonsCall;
    std::uintptr_t syncRosterOrder;
    std::size_t rosterInTown;
    std::size_t showRosterChromeSlot;
    std::size_t beginRows;
    std::size_t endRows;
    std::size_t stride;
    std::size_t targetY;
    std::size_t displayedY;
    std::size_t rowExtent;
    std::size_t scrollOffset;
    std::size_t insertionPreview;
    std::size_t selectedIndex;
    std::size_t lastFocusedIndex;
    std::size_t updateSlot;
    std::size_t displayedScroll;
    std::uintptr_t initText;
    std::uintptr_t drawText;
    std::uintptr_t freeText;
    std::uintptr_t resolveFont;
    std::uintptr_t setTextColor;
    std::uintptr_t fontId;
    std::uintptr_t currentFont;
    std::uintptr_t rowHeight;
    std::uintptr_t viewportOrigin;
    std::uintptr_t visibleRows;
    std::uintptr_t saveRoots;
    std::uintptr_t campaign;
    std::uintptr_t networkMode;
    std::size_t campaignRootSlot;
    std::size_t rootName;
    std::size_t cardEntry;
    std::size_t pendingRemoval;
    std::uintptr_t rosterDropVtable;
    std::uintptr_t rosterDrop;
    std::size_t rosterDropSlot;
    std::size_t rosterDropContext;
    std::uintptr_t windowToUi;
    std::uintptr_t windowViewportOrigin;
    std::uintptr_t windowViewportScale;
    std::uintptr_t guiMousePosition;
    std::uintptr_t inputContext;
    std::size_t inputLeftDown;
    std::size_t inputRightDown;
    std::uintptr_t resolveSprite;
    std::uintptr_t rosterSkin;
    std::size_t rosterSkinWidth;
    std::size_t campaignRosterBegin;
    std::size_t campaignRosterEnd;
    std::size_t entryStatus;
    std::uintptr_t assignSprite;
    std::uintptr_t solidSprite;
    std::uintptr_t appendWidget;
    std::uintptr_t packColorChannel;
    std::uintptr_t rosterCardDragVtable;
    std::uintptr_t heroDragDataVtable;
    std::size_t cardDragContext;
    std::size_t inputDropTargetId;
    std::size_t inputDragSource;
    std::size_t inputDragObject;
    std::size_t dragObjectData;
    std::size_t dragDataHero;
    std::size_t entryHero;
    std::size_t heroGuid;
};

inline constexpr BuildProfile gogX64{
    .sha256 = {
        0xca, 0x2c, 0x4d, 0xe2, 0x79, 0xfe, 0xb2, 0x93, 0xfb, 0x40, 0x6f, 0x46, 0x09, 0x6c, 0x18, 0x24,
        0xd3, 0x1f, 0xaf, 0xfd, 0x06, 0x18, 0x5d, 0x26, 0x86, 0xda, 0x35, 0x41, 0xad, 0x52, 0xdd, 0xfb
    },
    .townGlobal = 0x1168190,
    .rosterVtable = 0xe9ed08,
    .showRosterChrome = 0x6a7520,
    .scrollUpdate = 0x6a6530,
    .showScrollButtons = 0x6ac2f0,
    .showScrollButtonsCall = 0x6a71f7,
    .syncRosterOrder = 0x6a5cd0,
    .rosterInTown = 0x2f48,
    .showRosterChromeSlot = 0xc0,
    .beginRows = 0xa0,
    .endRows = 0xa8,
    .stride = 0x40,
    .targetY = 0x0c,
    .displayedY = 0x14,
    .rowExtent = 0x28,
    .scrollOffset = 0x1d8,
    .insertionPreview = 0x1ec,
    .selectedIndex = 0x3e0,
    .lastFocusedIndex = 0x3e8,
    .updateSlot = 0x90,
    .displayedScroll = 0x1d4,
    .initText = 0x2726a0,
    .drawText = 0x2782c0,
    .freeText = 0x272860,
    .resolveFont = 0x271220,
    .setTextColor = 0x272ab0,
    .fontId = 0x2a58e84,
    .currentFont = 0x25fcae8,
    .rowHeight = 0x2b67aa4,
    .viewportOrigin = 0x2b67a98,
    .visibleRows = 0x2b67aa8,
    .saveRoots = 0x115f0a8,
    .campaign = 0x1167f78,
    .networkMode = 0x2a472cb,
    .campaignRootSlot = 0x38,
    .rootName = 0x20,
    .cardEntry = 0x90,
    .pendingRemoval = 0x1e4,
    .rosterDropVtable = 0xe9eb58,
    .rosterDrop = 0x6a55e0,
    .rosterDropSlot = 0x20,
    .rosterDropContext = 0x80,
    .windowToUi = 0x26ca40,
    .windowViewportOrigin = 0x2c14060,
    .windowViewportScale = 0x2c14068,
    .guiMousePosition = 0x273510,
    .inputContext = 0x1167370,
    .inputLeftDown = 0x22c,
    .inputRightDown = 0x254,
    .resolveSprite = 0x259f50,
    .rosterSkin = 0x2b67a00,
    .rosterSkinWidth = 0x14,
    .campaignRosterBegin = 0x20,
    .campaignRosterEnd = 0x28,
    .entryStatus = 0x15b0,
    .assignSprite = 0x24c410,
    .solidSprite = 0x10723e0,
    .appendWidget = 0x274bb0,
    .packColorChannel = 0x2308a0,
    .rosterCardDragVtable = 0xe9e4b8,
    .heroDragDataVtable = 0xebcb50,
    .cardDragContext = 0x78,
    .inputDropTargetId = 0x20,
    .inputDragSource = 0xe8,
    .inputDragObject = 0x1b0,
    .dragObjectData = 0x08,
    .dragDataHero = 0x08,
    .entryHero = 0x08,
    .heroGuid = 0x137c,
};

inline constexpr BuildProfile steamX64{
    .sha256 = {
        0xf9, 0xd9, 0x14, 0xca, 0x1d, 0x7d, 0x9a, 0xd3, 0xff, 0x4f, 0x15, 0x1a, 0x46, 0xe4, 0x85, 0x3e,
        0x53, 0x2c, 0xe1, 0xf5, 0xf1, 0x09, 0xf7, 0x00, 0xb0, 0xc1, 0x38, 0x1a, 0x3f, 0x7e, 0x0d, 0x12
    },
    .townGlobal = 0x118e360,
    .rosterVtable = 0xec00a0,
    .showRosterChrome = 0x6b5e20,
    .scrollUpdate = 0x6b4e30,
    .showScrollButtons = 0x6babf0,
    .showScrollButtonsCall = 0x6b5af7,
    .syncRosterOrder = 0x6b45d0,
    .rosterInTown = 0x2f48,
    .showRosterChromeSlot = 0xc0,
    .beginRows = 0xa0,
    .endRows = 0xa8,
    .stride = 0x40,
    .targetY = 0x0c,
    .displayedY = 0x14,
    .rowExtent = 0x28,
    .scrollOffset = 0x1d8,
    .insertionPreview = 0x1ec,
    .selectedIndex = 0x3e0,
    .lastFocusedIndex = 0x3e8,
    .updateSlot = 0x90,
    .displayedScroll = 0x1d4,
    .initText = 0x272790,
    .drawText = 0x2783b0,
    .freeText = 0x272950,
    .resolveFont = 0x271310,
    .setTextColor = 0x272ba0,
    .fontId = 0x2a7e9a4,
    .currentFont = 0x2622cd8,
    .rowHeight = 0x2b8dc94,
    .viewportOrigin = 0x2b8dc88,
    .visibleRows = 0x2b8dc98,
    .saveRoots = 0x1185248,
    .campaign = 0x118e138,
    .networkMode = 0x2a6d4bb,
    .campaignRootSlot = 0x38,
    .rootName = 0x20,
    .cardEntry = 0x90,
    .pendingRemoval = 0x1e4,
    .rosterDropVtable = 0xebfed8,
    .rosterDrop = 0x6b3ee0,
    .rosterDropSlot = 0x20,
    .rosterDropContext = 0x80,
    .windowToUi = 0x26cb30,
    .windowViewportOrigin = 0x2c3a250,
    .windowViewportScale = 0x2c3a258,
    .guiMousePosition = 0x273600,
    .inputContext = 0x118d518,
    .inputLeftDown = 0x22c,
    .inputRightDown = 0x254,
    .resolveSprite = 0x25a040,
    .rosterSkin = 0x2b8dbf0,
    .rosterSkinWidth = 0x14,
    .campaignRosterBegin = 0x20,
    .campaignRosterEnd = 0x28,
    .entryStatus = 0x15b0,
    .assignSprite = 0x24c500,
    .solidSprite = 0x10973e0,
    .appendWidget = 0x274ca0,
    .packColorChannel = 0x230990,
    .rosterCardDragVtable = 0xebf678,
    .heroDragDataVtable = 0xeddca0,
    .cardDragContext = 0x78,
    .inputDropTargetId = 0x20,
    .inputDragSource = 0xe8,
    .inputDragObject = 0x1b0,
    .dragObjectData = 0x08,
    .dragDataHero = 0x08,
    .entryHero = 0x08,
    .heroGuid = 0x137c,
};
}

std::optional<const ddpatch::BuildProfile*> identifyBuild(const wchar_t* path);
std::optional<bool> checkSupportedBuild(const wchar_t* path);
