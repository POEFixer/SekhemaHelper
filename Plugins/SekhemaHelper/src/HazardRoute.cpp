#include "HazardRoute.h"

#include <algorithm>
#include <cmath>

namespace sekhema {

// Whether every point between `from` and `to` lies on the straight line between those two.
static bool OnLine(const std::vector<RoutePoint>& p, size_t from, size_t to) {
    constexpr float kMaxOff = 0.25f;       // grid cells
    constexpr float kMaxHeightOff = 2.5f;  // world units, about a quarter of a cell
    const float x0 = static_cast<float>(p[from].at.x), y0 = static_cast<float>(p[from].at.y);
    const float dx = static_cast<float>(p[to].at.x) - x0, dy = static_cast<float>(p[to].at.y) - y0;
    const float dz = p[to].z - p[from].z;
    const float len2 = dx * dx + dy * dy;
    for (size_t i = from + 1; i < to; ++i) {
        const float px = static_cast<float>(p[i].at.x) - x0, py = static_cast<float>(p[i].at.y) - y0;
        const float t = len2 > 0.0f ? std::clamp((px * dx + py * dy) / len2, 0.0f, 1.0f) : 0.0f;
        const float ox = px - t * dx, oy = py - t * dy;
        if (ox * ox + oy * oy > kMaxOff * kMaxOff) return false;
        if (!(std::fabs(p[i].z - p[from].z - t * dz) <= kMaxHeightOff)) return false;
    }
    return true;
}

std::vector<RoutePoint> ThinRoute(const std::vector<GridPoint>& points, const std::vector<GridPoint>& keep,
                                  const HeightView& heights) {
    std::vector<RoutePoint> all;
    all.reserve(points.size());
    for (const GridPoint& p : points) all.push_back({ p, heights.At(p) });

    std::vector<RoutePoint> out;
    size_t next = 0;        // of `keep`
    size_t last = 0;        // the last kept point
    for (size_t i = 0; i < all.size(); ++i) {
        const bool must = next < keep.size() && all[i].at.x == keep[next].x && all[i].at.y == keep[next].y;
        if (must) ++next;
        // The point before is needed when the line from the last kept one no longer covers it.
        if (i > last + 1 && !OnLine(all, last, i)) {
            last = i - 1;
            out.push_back(all[last]);
        }
        if (i == 0 || must || i + 1 == all.size()) {
            last = i;
            out.push_back(all[i]);
        }
    }
    return out;
}

CrystalRoute ComputeCrystalRoute(RoutePlanner& planner,
                                 const std::vector<TrialMarker>& crystals,
                                 const std::vector<TrialDoor>& doors,
                                 const std::vector<GridPoint>& exitHints,
                                 const RoomRegion& region, uint64_t regionId,
                                 const HeightView& heights,
                                 int px, int py, int ex, int ey) {
    CrystalRoute route;
    if (crystals.empty()) return route;

    std::vector<GridPoint> points;
    points.reserve(crystals.size());
    for (const auto& c : crystals)
        points.push_back({ static_cast<int>(c.gridX), static_cast<int>(c.gridY) });

    // The exit is the closed completion door of this room farthest from the entry point: the
    // other closed one is the seal right where the player came in.
    const TrialDoor* exit = nullptr;
    long long exitD = -1;
    for (const auto& d : doors) {
        if (d.kind != DoorKind::Completion || d.open) continue;
        if (region.valid && !region.Contains(d.gridX, d.gridY, 4)) continue;
        const long long dx = static_cast<long long>(d.gridX) - ex;
        const long long dy = static_cast<long long>(d.gridY) - ey;
        const long long dist = dx * dx + dy * dy;
        if (dist > exitD) { exitD = dist; exit = &d; }
    }

    GridPoint doorPt{};
    const GridPoint* doorArg = nullptr;
    if (exit) {
        doorPt = { static_cast<int>(exit->gridX), static_cast<int>(exit->gridY) };
        doorArg = &doorPt;
    } else {
        // No door entity yet: the hint near this room that is farthest from the entry point. The
        // limits are generous (an Escape room spans well over 500 cells, and its pedestal stands
        // past the sealed gate); the dilated region still leaves out other rooms' pedestals. The
        // planner snaps the end to the nearest in-room cell, the gate's near side.
        long long hintD = -1;
        for (const auto& hpt : exitHints) {
            const long long pdx = static_cast<long long>(hpt.x) - px;
            const long long pdy = static_cast<long long>(hpt.y) - py;
            if (pdx * pdx + pdy * pdy > 900LL * 900LL) continue;
            if (region.valid && !region.Contains(static_cast<float>(hpt.x),
                                                 static_cast<float>(hpt.y), 20))
                continue;
            const long long dx = static_cast<long long>(hpt.x) - ex;
            const long long dy = static_cast<long long>(hpt.y) - ey;
            const long long dist = dx * dx + dy * dy;
            if (dist > hintD) { hintD = dist; doorPt = hpt; }
        }
        if (hintD >= 0) doorArg = &doorPt;
    }

    const PlannedRoute planned = planner.Plan(region, regionId, { px, py }, points, doorArg);
    route.polyline = ThinRoute(planned.polyline, planned.stops, heights);
    for (const GridPoint& stop : planned.stops) route.stops.push_back({ stop, heights.At(stop) });
    route.walkable = planned.walkable;
    route.hasDoor  = planned.hasDoor;
    route.doorPoint= { planned.doorPoint, heights.At(planned.doorPoint) };
    return route;
}

} // namespace sekhema
