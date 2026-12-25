#include "Engine.h"
#include "WeightCalculator.h"
#include "PathFinder.h"

namespace sekhema {

void Evaluate(SekhemaFloor& floor, const WeightProfile& profile,
              const PlayerDefenses& defenses, const SekhemaResources& resources) {
    for (auto& layer : floor.layers) {
        for (auto& room : layer) {
            room.score = ScoreRoom(room, profile, defenses, resources);
            double aw  = AfflictionWeight(room.affliction, profile, defenses);
            room.risk  = RiskFor(aw, !room.affliction.empty());
        }
    }
    ComputeBestPath(floor);
}

} // namespace sekhema
