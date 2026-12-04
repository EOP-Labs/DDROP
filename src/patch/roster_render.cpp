#include "runtime.hpp"
#include <utility>
#include <bit>
#include <cmath>
#include <limits>

namespace ddpatch {
using ShowRosterChrome = void(*)(void*);
namespace {
constexpr float addGroupLeftInset = 12.0f;

enum class WidgetType : unsigned { sprite = 5, dropTarget = 10 };

class WidgetDescriptor {
public:
    using Destroy = void(*)(void*);

    WidgetDescriptor(std::uintptr_t base, const BuildProfile& profile)
        : destroy_(reinterpret_cast<Destroy>(base + profile.freeText)) {
        reinterpret_cast<void(*)(void*)>(base + profile.initText)(data());
    }
    ~WidgetDescriptor() { destroy_(data()); }
    WidgetDescriptor(const WidgetDescriptor&) = delete;
    WidgetDescriptor& operator=(const WidgetDescriptor&) = delete;

    void* data() { return bytes_.data(); }
    void* sprite() { return bytes_.data() + 0x40; }
    void position(Point value) { set(0x18, value); }
    void size(Point value) { set(0x130, value); }
    void unconstrainedWidth() { set(0x130, std::numeric_limits<float>::infinity()); }
    void dropTarget(std::uint64_t id, std::uintptr_t context) {
        set(0x08, id);
        set(0x28, context);
    }

private:
    template<class T> void set(std::size_t offset, T value) {
        std::memcpy(bytes_.data() + offset, &value, sizeof(value));
    }

    alignas(16) std::array<std::byte, 0x400> bytes_{};
    Destroy destroy_;
};

constexpr std::size_t commandColorOffset = 0x188;
}

std::optional<Point> RosterRuntime::uiMouse(std::uintptr_t base, Point windowPoint) {
    Point viewport{}, scale{};
    if (!readLocal(base + profile.windowViewportOrigin, viewport) ||
        !readLocal(base + profile.windowViewportScale, scale) || !(scale.x > 0) || !(scale.y > 0))
    {
        return std::nullopt;
    }
    const std::array input{(windowPoint.x - viewport.x) / scale.x, (windowPoint.y - viewport.y) / scale.y, 0.0f};
    std::array<float, 3> result{};
    using Transform = float*(*)(float*, const float*);
    reinterpret_cast<Transform>(base + profile.windowToUi)(result.data(), input.data());
    if (!std::isfinite(result[0]) || !std::isfinite(result[1]))
    {
        return std::nullopt;
    }
    return Point{result[0], result[1]};
}

std::optional<ddpatch::ClientProjection> RosterRuntime::clientProjection(std::uintptr_t base) {
    RECT area{};
    if (!gameWindow || !GetClientRect(gameWindow, &area) || area.right <= 0 || area.bottom <= 0)
    {
        return std::nullopt;
    }
    const Point extent{static_cast<float>(area.right), static_cast<float>(area.bottom)};
    const auto origin = uiMouse(base, {0, 0});
    const auto right = uiMouse(base, {extent.x, 0});
    const auto bottom = uiMouse(base, {0, extent.y});
    if (!origin || !right || !bottom)
    {
        return std::nullopt;
    }
    return ddpatch::ClientProjection{*origin, {right->x - origin->x, right->y - origin->y},
                                   {bottom->x - origin->x, bottom->y - origin->y}, extent};
}

std::optional<RECT> clientRect(const ddpatch::ClientProjection& projection, ddpatch::Bounds box) {
    const auto upper = projection.toClient(box.topLeft);
    const auto lower = projection.toClient({box.topLeft.x + box.size.x, box.topLeft.y + box.size.y});
    if (!upper || !lower)
    {
        return std::nullopt;
    }
    const auto clip = [](float value, float cap) { return static_cast<LONG>(std::clamp(value, 0.0f, cap)); };
    const RECT bounds{
        clip(std::min(upper->x, lower->x), projection.extent.x),
        clip(std::min(upper->y, lower->y), projection.extent.y),
        clip(std::max(upper->x, lower->x), projection.extent.x),
        clip(std::max(upper->y, lower->y), projection.extent.y)
    };
    return bounds.right > bounds.left && bounds.bottom > bounds.top ? std::optional(bounds) : std::nullopt;
}

void RosterRuntime::drawLabel(std::uintptr_t base, Point position, const std::string& label, std::uint32_t color) {
    WidgetDescriptor descriptor(base, profile);
    descriptor.position(position);
    descriptor.unconstrainedWidth();
    reinterpret_cast<void(*)(std::uint32_t)>(base + profile.setTextColor)(color);
    reinterpret_cast<void(*)(void*, const char*)>(base + profile.drawText)(descriptor.data(), label.c_str());
}

void RosterRuntime::drawSolid(std::uintptr_t base, ddpatch::Bounds box, std::uint32_t argb) {
    WidgetDescriptor descriptor(base, profile);
    auto* sprite = descriptor.sprite();
    reinterpret_cast<void(*)(void*, const void*)>(base + profile.assignSprite)(
        sprite, reinterpret_cast<const void*>(base + profile.solidSprite));
    const auto resolved = reinterpret_cast<std::uintptr_t(*)(const void*)>(base + profile.resolveSprite)(sprite);
    if (resolved)
    {
        descriptor.position(box.topLeft);
        descriptor.size(box.size);
        auto* command = reinterpret_cast<std::byte*(*)(unsigned, const void*)>(base + profile.appendWidget)(
            static_cast<unsigned>(WidgetType::sprite), descriptor.data());
        if (command)
        {
            const auto pack = reinterpret_cast<std::uint16_t(*)(std::uint32_t)>(base + profile.packColorChannel);
            std::uint64_t color = 0;
            for (unsigned shift = 0; shift < 32; shift += 8)
            {
                const auto channel = static_cast<float>((argb >> shift) & 0xff) / 255.0f;
                color |= static_cast<std::uint64_t>(pack(std::bit_cast<std::uint32_t>(channel))) << (shift * 2);
            }
            std::memcpy(command + commandColorOffset, &color, sizeof(color));
        }
    }
}

void RosterRuntime::registerGroupDrop(std::uintptr_t base, std::uintptr_t roster, const DropTarget& target) {
    WidgetDescriptor descriptor(base, profile);
    descriptor.dropTarget(target.widgetId, roster + profile.rosterDropContext);
    descriptor.position(target.bounds.topLeft);
    descriptor.size(target.bounds.size);
    reinterpret_cast<void*(*)(unsigned, const void*)>(base + profile.appendWidget)(
        static_cast<unsigned>(WidgetType::dropTarget), descriptor.data());
}

bool groupCanAccept(const ddgroups::Group& group, std::uint32_t guid) {
    return std::find(group.slots.begin(), group.slots.end(), guid) != group.slots.end() ||
           std::find(group.slots.begin(), group.slots.end(), std::nullopt) != group.slots.end();
}

void RosterRuntime::drawCardDropTargets(std::uintptr_t base, std::uintptr_t roster, const Row* rows, ddpatch::Bounds viewport,
                         float topInset, float rowHeight, float scroll, std::uint32_t guid, bool sourceGrouped, Point cursor) {
    constexpr std::uint64_t cardDropId = 0x4444430000000000ull;
    const float viewTop = viewport.topLeft.y + topInset;
    const float viewBottom = viewport.topLeft.y + viewport.size.y;
    for (const auto& member : projected.visibleCards)
    {
        if (member.guid == guid || (member.group ? *member.group >= campaign.groups.size() : sourceGrouped))
        {
            continue;
        }
        const float top = viewport.topLeft.y + field<float>(rows[member.row], profile.displayedY) - scroll;
        if (!std::isfinite(top) || top >= viewBottom || top + rowHeight <= viewTop)
        {
            continue;
        }
        const auto* group = member.group ? &campaign.groups[*member.group] : nullptr;
        const ddpatch::Bounds card{{viewport.topLeft.x, top}, {viewport.size.x, rowHeight}};
        const auto bands = ddpatch::cardDropBands(card, viewTop, viewBottom);
        for (std::size_t side = 0; side < bands.size(); ++side)
        {
            const auto& box = bands[side];
            if (!(box.size.y > 0))
            {
                continue;
            }
            const auto id = cardDropId | (static_cast<std::uint64_t>(member.guid) << 1) | side;
            dropFrame.targets.push_back({id, box, group ? std::optional(group->name) : std::nullopt,
                                        ddgroups::DropAnchor{member.guid, side != 0}});
            registerGroupDrop(base, roster, dropFrame.targets.back());
            if (!ddpatch::hitBand(cursor.x, cursor.y, box.topLeft.x, box.topLeft.y, box.size.x, box.size.y))
            {
                continue;
            }
            const float thickness = std::min(5.0f, box.size.y);
            const float y = side == 0 ? box.topLeft.y : box.topLeft.y + box.size.y - thickness;
            drawSolid(base, {{box.topLeft.x, y}, {box.size.x, thickness}},
                      !group || groupCanAccept(*group, guid) ? 0xffbfd578 : 0xffe87965);
        }
    }
}

void RosterRuntime::drawHeader(std::uintptr_t base, std::uintptr_t roster) {
    dropFrame.targets.clear();
    if (campaign.name.empty() || !campaign.address)
    {
        publishTargets({});
        return;
    }
    std::uintptr_t begin = 0;
    std::size_t count = 0;
    Point origin{};
    float scroll = 0, rowHeight = 0;
    std::uint32_t visible = 0, fontId = 0, skinWidth = 0;
    const bool hasRows = projected.roster == roster && rowsOf(roster, begin, count) && count &&
        begin == projected.begin && count == projected.cards.size() &&
        readLocal(roster + profile.displayedScroll, scroll) && std::isfinite(scroll);
    if (!readLocal(base + profile.viewportOrigin, origin) || !readLocal(base + profile.rowHeight, rowHeight) ||
        !readLocal(base + profile.visibleRows, visible) || !readLocal(base + profile.fontId, fontId) ||
        !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(rowHeight) ||
        !(rowHeight > 0) || !visible)
    {
        publishTargets({});
        return;
    }

    using ResolveSprite = std::uintptr_t(*)(std::uintptr_t);
    const auto skin = reinterpret_cast<ResolveSprite>(base + profile.resolveSprite)(base + profile.rosterSkin);
    if (skin)
    {
        readLocal(skin + profile.rosterSkinWidth, skinWidth);
    }
    const auto font = reinterpret_cast<std::uintptr_t(*)(std::uint32_t)>(base + profile.resolveFont)(fontId);
    if (!font)
    {
        publishTargets({});
        return;
    }
    auto& gameFont = *reinterpret_cast<std::uintptr_t*>(base + profile.currentFont);
    const auto oldFont = gameFont;
    gameFont = font;
    const auto* rows = reinterpret_cast<const Row*>(begin);
    const auto client = clientProjection(base);
    const float width = skinWidth ? static_cast<float>(skinWidth) :
        (client ? std::max(0.0f, client->origin.x + client->across.x - origin.x) : 0.0f);
    std::vector<ClickTarget> targets;
    targets.reserve(2 * projected.headers.size() + 1);
    DWORD foregroundPid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundPid);
    const bool acceptsInput = foregroundPid == GetCurrentProcessId();
    const auto drag = hasRows && acceptsInput && popup.group.empty() && renameGroup.empty() ? rosterDrag(base) : std::nullopt;
    const bool dragging = drag && std::find(projected.cards.begin(), projected.cards.end(), drag->card) != projected.cards.end();
    const bool sourceGrouped = dragging &&
        std::any_of(projected.visibleCards.begin(), projected.visibleCards.end(), [&](const VisibleCard& card) {
            return card.group && card.guid == drag->guid;
        });
    const bool showUngroup = sourceGrouped && width > 0;
    const float viewHeight = rowHeight * static_cast<float>(visible);
    const float controlsHeight = rowHeight * addGroupHeightRatio;
    const float listTop = origin.y + controlsHeight;
    const float dropHeight = viewHeight - (showUngroup ? projected.height : 0.0f);
    const float dropBottom = origin.y + dropHeight;
    if (dragging)
    {
        dropFrame = {roster, campaign.address, GetTickCount64(), {}};
        dropFrame.targets.reserve(campaign.groups.size() + 2 * projected.visibleCards.size() + (showUngroup ? 1 : 0));
    }
    Point nativeCursor{NAN, NAN};
    if (acceptsInput)
    {
        using GuiMousePosition = std::uint8_t(*)(float*, float*);
        reinterpret_cast<GuiMousePosition>(base + profile.guiMousePosition)(&nativeCursor.x, &nativeCursor.y);
    }
    POINT cursorPx{};
    const bool hasClientCursor = acceptsInput && gameWindow && GetCursorPos(&cursorPx) && ScreenToClient(gameWindow, &cursorPx);
    std::optional<MenuAction> hovered, hoveredClient;
    std::optional<float> popupAnchor;
    for (std::size_t i = 0; hasRows && i < projected.headers.size(); ++i)
    {
        auto& header = projected.headers[i];
        const bool trailing = header.beforeRow == projected.visibleRows;
        const auto anchor = trailing && projected.visibleRows ? projected.visibleRows - 1 : header.beforeRow;
        const auto nativeY = projected.visibleRows ?
            field<float>(rows[anchor], profile.displayedY) - projected.shifts[anchor] : projected.hiddenPositions.front()[1];
        const auto y = listTop + nativeY + (trailing && projected.visibleRows ? rowHeight : 0.0f) +
            static_cast<float>(i) * projected.height - scroll + 2.0f;
        if (!std::isfinite(y) || y < listTop || y >= origin.y + viewHeight)
        {
            continue;
        }
        const bool groupHeader = header.action == Action::SelectGroup;
        const float top = std::max(listTop, y - 2.0f);
        const float bottom = std::min(origin.y + viewHeight, y - 2.0f + projected.height);
        const ddpatch::Bounds headerBox{{origin.x, top}, {width, bottom - top}};
        const auto [arrow, title] = ddpatch::groupHeaderZones(headerBox);
        if (groupHeader && header.group == popup.group)
        {
            popupAnchor = top;
        }
        const auto track = [&](ddpatch::Bounds box, Action command) {
            if (dragging)
            {
                return false;
            }
            const MenuAction action{header.group, command};
            bool hover = ddpatch::hitBand(nativeCursor.x, nativeCursor.y, box.topLeft.x, box.topLeft.y,
                                          box.size.x, box.size.y);
            if (hover)
            {
                hovered = action;
            }
            if (client)
            {
                if (const auto bounds = clientRect(*client, box))
                {
                    targets.push_back({*bounds, action});
                    if (hasClientCursor && PtInRect(&*bounds, cursorPx))
                    {
                        hoveredClient = action;
                        hover = true;
                    }
                }
            }
            return hover;
        };
        const bool hoverArrow = groupHeader && track(arrow, Action::ToggleGroup);
        const bool hoverTitle = track(groupHeader ? title : headerBox, header.action);
        const auto defaultColor = header.active ? 0xffe9d59fu : 0xffffffffu;
        auto color = hoverTitle ? 0xff80d8ffu : defaultColor;
        const float targetBottom = std::min(bottom, dropBottom);
        if (dragging && groupHeader && width > 0 && targetBottom > top)
        {
            constexpr std::uint64_t groupDropId = 0x4444475200000000ull;
            const ddpatch::Bounds box{{origin.x, top}, {width, targetBottom - top}};
            dropFrame.targets.push_back({groupDropId + i, box, header.group, {}});
            registerGroupDrop(base, roster, dropFrame.targets.back());
            if (ddpatch::hitBand(nativeCursor.x, nativeCursor.y, origin.x, top, width, targetBottom - top))
            {
                const auto group = std::find_if(campaign.groups.begin(), campaign.groups.end(), [&](const ddgroups::Group& candidate) {
                    return candidate.name == header.group;
                });
                const bool available = group != campaign.groups.end() && groupCanAccept(*group, drag->guid);
                drawSolid(base, box, available ? 0xff344626 : 0xff4e2624);
                color = available ? 0xffdbef9fu : 0xffffad9cu;
            }
        }
        if (groupHeader && arrow.size.x > 0 && arrow.size.y > 0)
        {
            const auto size = std::min({18.0f, arrow.size.x * 0.6f, arrow.size.y * 0.65f});
            const Point center{arrow.topLeft.x + arrow.size.x * 0.5f, arrow.topLeft.y + arrow.size.y * 0.5f};
            const auto step = size / 6.0f;
            const auto arrowColor = hoverArrow ? 0xff80d8ffu : defaultColor;
            for (int segment = 0; segment < 6; ++segment)
            {
                const auto offset = static_cast<float>(segment) * step;
                const auto length = size - offset;
                const ddpatch::Bounds strip = header.collapsed
                    ? ddpatch::Bounds{{center.x - size * 0.5f + offset, center.y - length * 0.5f}, {step, length}}
                    : ddpatch::Bounds{{center.x - length * 0.5f, center.y - size * 0.5f + offset}, {length, step}};
                drawSolid(base, strip, arrowColor);
            }
        }
        drawLabel(base, {groupHeader ? title.topLeft.x + 4.0f : origin.x + 12.0f, y}, header.name, color);
    }
    if (dragging && width > 0 && !campaign.groups.empty())
    {
        drawCardDropTargets(base, roster, rows, {origin, {width, dropHeight}}, controlsHeight,
                            rowHeight, scroll, drag->guid, sourceGrouped, nativeCursor);
    }
    if (showUngroup)
    {
        constexpr std::uint64_t ungroupDropId = 0x4444554e00000000ull;
        const ddpatch::Bounds box{{origin.x, dropBottom}, {width, projected.height}};
        dropFrame.targets.push_back({ungroupDropId, box, {}, {}});
        registerGroupDrop(base, roster, dropFrame.targets.back());
        const bool hover = ddpatch::hitBand(nativeCursor.x, nativeCursor.y, origin.x, dropBottom, width, projected.height);
        drawSolid(base, box, hover ? 0xff344626 : 0xff241c16);
        drawLabel(base, {origin.x + 12.0f, dropBottom + 2.0f}, "Ungrouped", hover ? 0xffdbef9fu : 0xffe9d59fu);
    }
    if (width > 0)
    {
        const Point buttonOrigin{origin.x + addGroupLeftInset, origin.y};
        const ddpatch::Bounds button{buttonOrigin, {width, controlsHeight}};
        const bool enabled = !dragging && renameGroup.empty();
        bool hover = enabled && ddpatch::hitBand(nativeCursor.x, nativeCursor.y,
                                                  buttonOrigin.x, buttonOrigin.y, width, controlsHeight);
        const MenuAction addGroup{{}, Action::AddGroup};
        if (enabled && client)
        {
            if (const auto bounds = clientRect(*client, button))
            {
                targets.push_back({*bounds, addGroup});
                hover |= hasClientCursor && PtInRect(&*bounds, cursorPx);
            }
        }
        if (hover)
        {
            hovered = addGroup;
        }
        const float border = std::min(2.0f, 0.25f * std::min(width, controlsHeight));
        drawSolid(base, button, 0xffffffff);
        drawSolid(base, {{buttonOrigin.x + border, buttonOrigin.y + border},
            {width - 2 * border, controlsHeight - 2 * border}}, hover ? 0xff211b17 : 0xff0b0a09);
        std::string label = "Add Group";
        if (GetTickCount64() < campaign.feedbackUntil && (campaign.groups.empty() || campaign.feedback == "CREATED"))
        {
            label += "  [" + campaign.feedback + "]";
        }
        drawLabel(base, {buttonOrigin.x + 12.0f, buttonOrigin.y + 2.0f}, label,
                  enabled ? 0xffe9d59fu : 0xffa39a8au);
    }
    const auto headerHover = hovered ? hovered : hoveredClient;
    std::optional<MenuAction> menuHover;
    if (!popup.group.empty() && !popup.items.empty())
    {
        constexpr float pitch = 37.0f;
        const auto box = ddpatch::menuBounds(origin.x, popupAnchor.value_or(listTop), listTop,
            origin.y + viewHeight, pitch, popup.items.size());
        drawSolid(base, {{box.topLeft.x - 2, box.topLeft.y - 2}, {box.size.x + 4, box.size.y + 4}}, 0xff67503a);
        drawSolid(base, box, 0xff161311);
        for (std::size_t i = 0; i < popup.items.size(); ++i)
        {
            const auto& item = popup.items[i];
            const float y = box.topLeft.y + pitch * static_cast<float>(i);
            const ddpatch::Bounds row{{box.topLeft.x, y}, {box.size.x, pitch}};
            bool hover = item.action && ddpatch::hitBand(nativeCursor.x, nativeCursor.y,
                row.topLeft.x, row.topLeft.y, row.size.x, row.size.y);
            if (item.action && client)
            {
                if (const auto bounds = clientRect(*client, row))
                {
                    targets.push_back({*bounds, {popup.group, *item.action}});
                    hover |= hasClientCursor && PtInRect(&*bounds, cursorPx);
                }
            }
            if (hover)
            {
                menuHover = MenuAction{popup.group, *item.action};
            }
            if (hover || popup.keyboardRow == i)
            {
                drawSolid(base, row, 0xff44321f);
            }
            const bool destructive = item.action == Action::AskDelete || item.action == Action::ConfirmDelete;
            const auto color = destructive ? 0xffe69583 : (item.action ? 0xffe9d59f : 0xffc1b8a5);
            drawLabel(base, {box.topLeft.x + 12.0f, y + 3.0f}, item.label, color);
        }
    }
    reinterpret_cast<void(*)(std::uint32_t)>(base + profile.setTextColor)(0xffffffff);
    gameFont = oldFont;
    publishTargets(std::move(targets));
    samplePointer(acceptsInput, headerHover, menuHover);
}

void RosterRuntime::showRosterChrome(void* roster) {
    const auto base = imageBase.load();
    const auto original = reinterpret_cast<ShowRosterChrome>(base + profile.showRosterChrome);
    original(roster);
    const auto address = reinterpret_cast<std::uintptr_t>(roster);
    if (isTownRoster(base, address))
    {
        lastTownDraw = GetTickCount64();
        drawHeader(base, address);
    }
}
}
