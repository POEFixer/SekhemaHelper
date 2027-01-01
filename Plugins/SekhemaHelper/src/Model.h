#pragma once
#include <string>
#include <vector>

namespace sekhema {

// Per-room base added to every ScoreRoom result. It is NOT a weight: it must be
// removed before summing scores along a path, otherwise a longer branch wins on
// room-count alone (1e6 per extra room) and the configured weights stop mattering.
inline constexpr double kRoomScoreBase = 1000000.0;

// Unknown: a defence its weight is computed from is not known, and nothing else makes it harmful.
enum class Risk { None, Minor, Moderate, Severe, Unknown };

// What a room's affliction adds to its value, and what that number is made of.
struct AfflictionCost {
    double weight     = 0.0;    // what counts
    double computed   = 0.0;    // the part that comes from the player's defences
    bool   isComputed = false;  // there is such a part
    bool   cancelled  = false;  // weighs 0 because the player wears Queen of the Forest
    bool   known      = true;   // false: something it depends on could not be read, so it can be wrong
};

struct SekhemaRoom {
    std::string roomType;     // "Hourglass","Chalice","Escape","Ritual","Gauntlet","Boss",""
    std::string affliction;   // display name; "" if none
    std::string reward;       // "Boon","Large Fountain","Merchant",...; "" if none
    std::vector<int> connections; // indices into the NEXT layer
    double typeWeight = 0.0, rewardWeight = 0.0;
    double rewardPenalty = 0.0;     // the part of rewardWeight that Sacred Water or Honour adds
    AfflictionCost afflictionCost;
    double score     = 0.0;   // kRoomScoreBase plus the three weights (ScoreRoom)
    double pathScore = 0.0;   // the weights along the best way onward, this room's included, without the bases
    int    nextOnPath = -1;   // the next layer's room on that way, -1 at its end
    Risk   risk      = Risk::None;
    bool   onBestPath= false;
    bool   isChosen  = false;   // the committed choice of its layer

    // The game sends a room's contents as a whole when it reveals the room: with any of them known,
    // an empty affliction means that the game names none (none to be seen under Purple Smoke either).
    bool Revealed() const { return !roomType.empty() || !affliction.empty() || !reward.empty(); }
};

struct SekhemaFloor {
    std::vector<std::vector<SekhemaRoom>> layers; // layers[layer][room]
    int  playerLayer = 0;       // -1 before the first choice
    int  playerRoom  = 0;       // -1 while not known
    bool valid       = false;       // at least one room is classified: room advice makes sense
    bool structurePresent = false;  // the layer graph resolved (>= 2 layers), rooms known or not:
                                     // the relic "The Burden of Leadership" hides the contents of
                                     // a live trial's rooms
    int  classifiedRooms  = 0;      // rooms with a known type, affliction or reward
    std::string floorTileset;   // "Caverns"/"Ruins"/"Depths"/"Abyss", "" until a room type is known

    const SekhemaRoom* CurrentRoom() const {
        if (playerLayer < 0 || playerLayer >= (int)layers.size()) return nullptr;
        const auto& L = layers[playerLayer];
        if (playerRoom < 0 || playerRoom >= (int)L.size()) return nullptr;
        return &L[playerRoom];
    }

    // The next-layer rooms reachable from the current room; before the first choice layer 0.
    std::vector<const SekhemaRoom*> Choices() const {
        std::vector<const SekhemaRoom*> out;
        if (playerLayer < 0) {
            if (!layers.empty())
                for (const auto& r : layers[0]) out.push_back(&r);
            return out;
        }
        const SekhemaRoom* cur = CurrentRoom();
        if (!cur) return out;
        int next = playerLayer + 1;
        if (next < 0 || next >= (int)layers.size()) return out;
        const auto& N = layers[next];
        for (int idx : cur->connections)
            if (idx >= 0 && idx < (int)N.size()) out.push_back(&N[idx]);
        return out;
    }
};

struct SekhemaResources {
    int   honourCurrent = 0, honourMax = 0;   // honourMax 0: not known
    float honourPct     = 0.0f;               // of honourMax, 0..100
    int   sacredWater   = 0;
    int   keysBronze = 0, keysSilver = 0, keysGold = 0;
    bool  valid = false;
};

// The maximum values, life and energy shield before reservation. A value that is not known is 0.
struct PlayerDefenses {
    int  armour = 0, evasion = 0, energyShield = 0, life = 0;
    bool hasQueenOfTheForest = false;

    bool vitalsKnown = false;   // life and energy shield
    bool armourKnown = false, evasionKnown = false, queenKnown = false;
};

} // namespace sekhema
