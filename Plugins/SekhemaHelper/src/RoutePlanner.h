#pragma once
// RoutePlanner.h — the walk that collects every crystal of a room and ends at its exit door:
// one Dijkstra distance / direction field per target over the RoomRegion's coarse grid (as the
// radar's PathFinder), and the visit order from the fields' distances. SDK-free.
#include "RoomRegion.h"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace sekhema {

struct PlannedRoute {
    std::vector<GridPoint> polyline;   // raw grid coords: player -> crystals[..] (-> door)
    std::vector<GridPoint> stops;      // crystal raw positions in visit order
    bool walkable = false;             // every crystal is on it and every leg is walked, none a straight line
    bool hasDoor = false;              // it ends at the door
    GridPoint doorPoint{};             // the raw door position
};

// Keeps the field of every target between plans: a field holds the walk distances TO its
// target, so it depends on the room and the target alone, and a plan after a player's move
// only reads the player's distances, orders the stops and walks the legs.
class RoutePlanner {
public:
    // `regionId` names the region's build: the fields of another one are dropped. `door`
    // (nullable) fixes the route's end. Crystals outside the room are skipped; without a valid
    // region, or with the player or every crystal outside it, the route is straight lines in the
    // given order. The visit order is the shortest one up to 12 crystals; beyond that always the
    // nearest next crystal, whatever the door.
    PlannedRoute Plan(const RoomRegion& region, uint64_t regionId, GridPoint playerRaw,
                      const std::vector<GridPoint>& crystalsRaw, const GridPoint* door);

    void Clear() { m_fields.clear(); m_hasRegion = false; }

private:
    // Over the player's component (inRoom) and stored for its bounding box alone: dist[cell] is
    // the walk to the target in coarse cells, dir[cell] the step towards it (1..8; 0: the target
    // itself or unreachable).
    struct Field {
        std::vector<float>   dist;
        std::vector<uint8_t> dir;
        GridPoint target{};                // coarse, in the room
        uint64_t  plan = 0;                // the last plan that used it
    };

    int  Cell(GridPoint coarse) const { return (coarse.y - m_boxY) * m_boxW + (coarse.x - m_boxX); }
    void TakeRegion(const RoomRegion& region, uint64_t regionId);
    const Field* FieldFor(const RoomRegion& region, GridPoint targetCoarse, int snapRadius);
    void BuildField(const RoomRegion& region, Field& field) const;
    bool Walk(const RoomRegion& region, const Field& field, GridPoint fromCoarse, std::vector<GridPoint>& out) const;

    bool     m_hasRegion = false;
    uint64_t m_regionId = 0;
    int m_boxX = 0, m_boxY = 0, m_boxW = 0, m_boxH = 0;   // the room's bounding box, coarse cells
    uint64_t m_plan = 0;
    std::unordered_map<int, Field> m_fields;              // by the target's Cell
};

} // namespace sekhema
