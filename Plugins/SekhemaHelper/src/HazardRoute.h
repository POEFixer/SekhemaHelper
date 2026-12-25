#pragma once
// HazardRoute.h — the crystal route of an Escape room: picks the room's exit door (it opens
// once all crystals are active) as the route's end, plans (RoutePlanner) and thins the line for
// drawing.
#include "EntityScanner.h"
#include "RoomRegion.h"
#include "RoutePlanner.h"
#include <cstdint>
#include <vector>

namespace sekhema {

// Terrain heights by grid cell: a view of the host's height grid (0 outside of it).
struct HeightView {
    const float* data = nullptr;
    int width = 0, height = 0;
    float At(GridPoint p) const {
        return data && p.x >= 0 && p.y >= 0 && p.x < width && p.y < height
                   ? data[static_cast<size_t>(p.y) * static_cast<size_t>(width) + p.x] : 0.0f;
    }
};

// A place of the route with its terrain height, read once when the route is planned.
struct RoutePoint { GridPoint at; float z = 0; };

struct CrystalRoute {
    std::vector<RoutePoint> polyline; // walkable path player -> crystals (-> exit door), thinned
    std::vector<RoutePoint> stops;    // crystal positions in visit order (for numbering)
    bool walkable = false;            // as PlannedRoute's
    bool hasDoor = false;             // the route ends at the exit, `doorPoint`
    RoutePoint doorPoint{};
};

// The route through `crystals` inside `region`. `doors`: all scanned trial doors. Door entities
// exist only near the player, so until the exit door appears one of `exitHints` (terrain
// markers: the KethAscendancy pedestals at the airlocks) stands in for it. entryGrid*: where the
// player entered the room, which tells the exit from the entry's seal. `regionId`: RoutePlanner.
CrystalRoute ComputeCrystalRoute(RoutePlanner& planner,
                                 const std::vector<TrialMarker>& crystals,
                                 const std::vector<TrialDoor>& doors,
                                 const std::vector<GridPoint>& exitHints,
                                 const RoomRegion& region, uint64_t regionId,
                                 const HeightView& heights,
                                 int playerGridX, int playerGridY,
                                 int entryGridX, int entryGridY);

// `points` without those that change nothing in the picture: each dropped one lies within a
// quarter of a cell of the line between its kept neighbours, and as near to that line's
// height. The map projection is linear in x, y and height, so the drawn line stays the same.
// The points of `keep` (in their order along the route) always stay.
std::vector<RoutePoint> ThinRoute(const std::vector<GridPoint>& points, const std::vector<GridPoint>& keep,
                                  const HeightView& heights);

} // namespace sekhema
