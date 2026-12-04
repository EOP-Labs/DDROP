#pragma once

#include "groups.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

namespace ddpatch {
struct Point { float x; float y; };
struct Bounds {
    Point topLeft;
    Point size;
};

inline Bounds menuBounds(float rosterLeft, float anchor, float top, float bottom, float rowHeight,
                         std::size_t rows) {
    const float width = 455.0f;
    const float height = static_cast<float>(rows) * rowHeight;
    return {{rosterLeft - width - 10.0f, std::clamp(anchor, top, std::max(top, bottom - height))},
            {width, height}};
}

struct ClientProjection {
    Point origin;
    Point across;
    Point down;
    Point extent;

    std::optional<Point> toClient(Point point) const {
        const auto det = across.x * down.y - across.y * down.x;
        if (!std::isfinite(det) || std::abs(det) < 0.0001f || !(extent.x > 0) || !(extent.y > 0))
        {
            return std::nullopt;
        }
        point = {point.x - origin.x, point.y - origin.y};
        Point result{extent.x * (point.x * down.y - point.y * down.x) / det,
                     extent.y * (across.x * point.y - across.y * point.x) / det};
        return std::isfinite(result.x) && std::isfinite(result.y) ? std::optional(result) : std::nullopt;
    }
};

inline bool hitBand(float x, float y, float left, float top, float width, float height) {
    return width > 0 && height > 0 && x >= left && x < left + width && y >= top && y < top + height;
}

inline std::array<Bounds, 2> groupHeaderZones(Bounds header) {
    const float toggleWidth = std::min(38.0f, header.size.x * 0.5f);
    return {{{header.topLeft, {toggleWidth, header.size.y}},
             {{header.topLeft.x + toggleWidth, header.topLeft.y}, {header.size.x - toggleWidth, header.size.y}}}};
}

inline std::array<Bounds, 2> cardDropBands(Bounds card, float viewTop, float viewBottom) {
    const float middle = card.topLeft.y + card.size.y * 0.5f;
    const std::array edges{card.topLeft.y, middle, card.topLeft.y + card.size.y};
    std::array<Bounds, 2> bands{};
    for (std::size_t i = 0; i < bands.size(); ++i)
    {
        const float top = std::max(edges[i], viewTop);
        const float bottom = std::min(edges[i + 1], viewBottom);
        bands[i] = {{card.topLeft.x, top}, {card.size.x, std::max(0.0f, bottom - top)}};
    }
    return bands;
}

template<class Target>
class HeaderPress {
public:
    std::optional<Target> sample(bool down, const std::optional<Target>& hovered) {
        auto released = down_ && !down && pressed_ == hovered ? pressed_ : std::nullopt;
        if (down && !down_)
        {
            pressed_ = hovered;
        }
        if (!down)
        {
            pressed_.reset();
        }
        down_ = down;
        return released;
    }

    void cancel() { pressed_.reset(); }

private:
    bool down_ = false;
    std::optional<Target> pressed_;
};

struct GroupBoundary { std::size_t beforeRow; std::size_t group; };
struct GroupOrder {
    std::vector<std::size_t> rows;
    std::vector<GroupBoundary> headers;
    std::vector<std::optional<std::size_t>> groupByInput;
    std::size_t ungroupedBegin = 0;
    std::size_t visibleCount = 0;
};

inline GroupOrder groupOrder(std::span<const std::uint32_t> guids, const ddgroups::Groups& groups,
                             std::span<const std::wstring> collapsed = {}) {
    GroupOrder order;
    order.groupByInput.resize(guids.size());
    std::vector<std::size_t> hidden;
    order.rows.reserve(guids.size());
    for (std::size_t group = 0; group < groups.size(); ++group)
    {
        order.headers.push_back({order.rows.size(), group});
        const bool folded = std::find(collapsed.begin(), collapsed.end(), groups[group].name) != collapsed.end();
        for (const auto guid : groups[group].slots)
        {
            if (!guid)
            {
                continue;
            }
            const auto row = std::find(guids.begin(), guids.end(), *guid);
            if (row == guids.end())
            {
                continue;
            }
            const auto index = static_cast<std::size_t>(row - guids.begin());
            if (order.groupByInput[index])
            {
                continue;
            }
            order.groupByInput[index] = group;
            (folded ? hidden : order.rows).push_back(index);
        }
    }
    order.ungroupedBegin = order.rows.size();
    for (std::size_t index = 0; index < guids.size(); ++index)
    {
        if (!order.groupByInput[index])
        {
            order.rows.push_back(index);
        }
    }
    order.visibleCount = order.rows.size();
    order.rows.insert(order.rows.end(), hidden.begin(), hidden.end());
    return order;
}

inline float ungroupedGap(const GroupOrder& order, float headerHeight) {
    return !order.headers.empty() && order.ungroupedBegin < order.visibleCount ? headerHeight * 0.65f : 0.0f;
}

inline std::optional<std::vector<std::size_t>> ungroupedMove(std::span<const std::uint32_t> guids,
        const GroupOrder& order, std::uint32_t guid, ddgroups::DropAnchor anchor) {
    if (guid == anchor.guid)
    {
        return std::nullopt;
    }
    const auto slots = std::span(order.rows).subspan(order.ungroupedBegin, order.visibleCount - order.ungroupedBegin);
    auto moved = std::vector(slots.begin(), slots.end());
    const auto source = std::find_if(moved.begin(), moved.end(), [&](std::size_t index) { return guids[index] == guid; });
    if (source == moved.end())
    {
        return std::nullopt;
    }
    const auto row = *source;
    moved.erase(source);
    const auto target = std::find_if(moved.begin(), moved.end(), [&](std::size_t index) { return guids[index] == anchor.guid; });
    if (target == moved.end())
    {
        return std::nullopt;
    }
    moved.insert(target + (anchor.after ? 1 : 0), row);
    if (std::equal(slots.begin(), slots.end(), moved.begin()))
    {
        return std::nullopt;
    }

    std::vector<std::size_t> permutation(guids.size());
    std::iota(permutation.begin(), permutation.end(), 0);
    for (std::size_t i = 0; i < slots.size(); ++i)
    {
        permutation[slots[i]] = moved[i];
    }
    return permutation;
}

inline int remapRow(std::span<const std::size_t> permutation, int oldIndex) {
    if (oldIndex < 0 || static_cast<std::size_t>(oldIndex) >= permutation.size())
    {
        return oldIndex;
    }
    const auto row = std::find(permutation.begin(), permutation.end(), static_cast<std::size_t>(oldIndex));
    return row == permutation.end() ? -1 : static_cast<int>(row - permutation.begin());
}

inline float rosterScrollLimit(float contentBottom, float viewportHeight) {
    return std::max(0.0f, std::ceil(contentBottom - viewportHeight));
}

inline float nativeScrollButtonOffset(float scroll, float limit, float pitch) {
    if (scroll <= 0.0f)
    {
        return 0.0f;
    }
    return scroll >= limit ? pitch * 3.0f : pitch;
}

struct ScrollPosition {
    float target;
    float displayed;
};

inline ScrollPosition advanceScroll(ScrollPosition position, float limit, float elapsed) {
    const float target = std::clamp(position.target, 0.0f, limit);
    const float displayed = std::clamp(position.displayed, 0.0f, limit);
    if (std::abs(target - displayed) < 1.0f)
    {
        return {target, target};
    }
    return {target, std::lerp(displayed, target, std::clamp(elapsed * 8.0f, 0.0f, 1.0f))};
}

inline float scrollToRow(float current, float rowTop, float rowHeight, float viewportHeight, float limit) {
    const auto rowBottom = rowTop + rowHeight;
    if (rowTop < current)
    {
        current = rowTop;
    }
    else if (rowBottom > current + viewportHeight)
    {
        current = rowBottom - viewportHeight;
    }
    return std::clamp(current, 0.0f, limit);
}
}
