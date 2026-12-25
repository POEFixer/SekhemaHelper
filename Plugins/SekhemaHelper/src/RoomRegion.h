#pragma once
// RoomRegion.h — the room the player is in, from the walkable grid.
//
// A Sekhema floor is one huge map whose rooms are pockets closed by walls and (Triggerable-
// blockage) doors. The room is the connected component of walkable cells around the player once
// every CLOSED door's gap is sealed; through an open door it grows into the next one.
//
// SDK-free. The raw grid holds one cell per nibble: even column = LOW, odd column = HIGH.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace sekhema {

struct GridPoint { int x = 0; int y = 0; };

struct DoorSeal {
    GridPoint pos;        // raw grid coords
    bool closed = false;  // only closed doors seal
};

// The crop around the player in coarse cells, and the player's component in it. A GridPoint of
// the Coarse* helpers and InBounds is a coarse cell of the crop, everything else is raw.
class RoomRegion {
public:
    bool valid = false;
    int gridSize = 3;                 // raw cells per coarse cell
    int cropX = 0, cropY = 0;         // raw origin of the crop
    int cw = 0, ch = 0;               // coarse dimensions
    std::vector<uint8_t> walk;        // coarse walkability AFTER door seals
    std::vector<uint8_t> inRoom;      // player's component (subset of walk)
    bool cut = false;                 // the component runs on past the crop's edge

    GridPoint ToCoarse(float rawX, float rawY) const {
        return { (static_cast<int>(rawX) - cropX) / gridSize,
                 (static_cast<int>(rawY) - cropY) / gridSize };
    }
    GridPoint ToRawCenter(GridPoint c) const {
        return { cropX + c.x * gridSize + gridSize / 2,
                 cropY + c.y * gridSize + gridSize / 2 };
    }
    bool InBounds(GridPoint c) const {
        return static_cast<unsigned>(c.x) < static_cast<unsigned>(cw) &&
               static_cast<unsigned>(c.y) < static_cast<unsigned>(ch);
    }
    bool CoarseWalkable(GridPoint c) const {
        return InBounds(c) && walk[c.y * cw + c.x] != 0;
    }
    bool CoarseInRoom(GridPoint c) const {
        return InBounds(c) && inRoom[c.y * cw + c.x] != 0;
    }

    // Whether a place belongs to the room. Up to `dilateCoarse` cells beside the component count
    // too: objects stand on unwalkable props (crystal pedestals, chest platforms).
    bool Contains(float rawX, float rawY, int dilateCoarse = 3) const;

    // Would a new build from this player position give the same room (with unchanged door
    // seals)? Not for a component the crop cut off, nor from a cell of another pocket.
    bool Holds(float rawX, float rawY) const;
};

// The region in the crop [player ± maxSpanRaw]: coarse cells within `sealRadiusRaw` of a closed
// door are sealed, then an 8-neighbour flood fill runs from the player's cell. Not valid when
// no walkable cell lies within 5 coarse cells of the player.
RoomRegion BuildRoomRegion(const uint8_t* grid, int w, int h, std::size_t sizeBytes,
                           float playerX, float playerY,
                           const std::vector<DoorSeal>& doors,
                           int gridSize = 3, int maxSpanRaw = 800,
                           int sealRadiusRaw = 9);

} // namespace sekhema
