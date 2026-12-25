#pragma once
// EntityScanner.h — the trial's objects among the entities near the player.
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "RunTracker.h"   // DoorKind
#include <cstdint>
#include <string>
#include <vector>

namespace sekhema {

struct TrialMarker {
    float       gridX  = 0, gridY = 0, worldZ = 0;
    int         chestTier = 0;   // 1=Bronze 2=Silver 3=Gold; 0=untiered (pots/urns)
    int         quality   = 0;   // the path's digit 1..3 (ChestTypes.h), 0 = none
    std::string label;           // chest content-type id (ChestTypes.h), else empty
    uint32_t    entityId = 0;
};

// A selector door's opening is the run tracker's room boundary; every closed door bounds the
// room region.
struct TrialDoor {
    uint32_t    entityId = 0;
    DoorKind    kind = DoorKind::Selector;
    bool        known = false;   // the state could be read this time
    bool        open = false;
    float       gridX = 0, gridY = 0;
    const char* debugName = "";
};

// A boss of the current floor.
struct TrialBoss {
    uint32_t entityId = 0;
    bool     alive = false;       // not known dead: a life the host has not read yet counts as alive
    int      hp = 0, maxHp = 0;
    float    gridX = 0, gridY = 0;
};

struct TrialEntities {
    std::vector<TrialMarker> crystals;
    std::vector<TrialMarker> chests;
    std::vector<TrialMarker> portals;
    std::vector<TrialMarker> levers;
    std::vector<TrialDoor>   doors;
    std::vector<TrialBoss>   bosses;
};

// Doors and the bosses of floor `floorNum` (1..4; 0: none) are always reported, with their
// live state. Crystals, chests, portals and levers only while unused and at most `maxDist` grid
// cells from the player (0: no limit): a coarse limit, the caller cuts them to the room.
TrialEntities ScanTrialEntities(const PluginSDK::Context* ctx,
                                const std::vector<PluginSDK::Entity>& entities,
                                float playerGridX, float playerGridY, float maxDist,
                                int floorNum);

} // namespace sekhema
