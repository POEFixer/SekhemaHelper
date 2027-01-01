#include "WeightCalculator.h"
#include <algorithm>

namespace sekhema {

static double TableWeight(const std::map<std::string,float>& m, const std::string& key) {
    auto it = m.find(key);
    return it == m.end() ? 0.0 : (double)it->second;
}

double ArmourRelevance(const PlayerDefenses& d) {
    double pool = std::max(double(d.armour + d.evasion), 4000.0);
    return double(d.armour) / pool;
}
double EvasionRelevance(const PlayerDefenses& d) {
    double pool = std::max(double(d.armour + d.evasion), 4000.0);
    return double(d.evasion) / pool;
}
double EnergyShieldRelevance(const PlayerDefenses& d) {
    double pool = std::max(double(d.energyShield + d.life), 4000.0);
    return double(d.energyShield) / pool;
}

double RoomTypeWeight(const std::string& roomType, const WeightProfile& p) {
    return TableWeight(p.roomTypeWeights, roomType);
}

std::optional<DefenceWeight> WeightFromDefences(const std::string& name, const PlayerDefenses& d) {
    const double K = 5000.0;
    const bool ratings = d.armourKnown && d.evasionKnown;
    if (name == "Sharpened Arrowhead") return DefenceWeight{ -K * ArmourRelevance(d), true, false, ratings };
    if (name == "Iron Manacles")       return DefenceWeight{ -K * EvasionRelevance(d), true, false, ratings };
    if (name == "Shattered Shield")    return DefenceWeight{ -K * EnergyShieldRelevance(d) * 0.5, false, true, d.vitalsKnown };
    if (name == "Corrosive Concoction")
        return DefenceWeight{ -K * (ArmourRelevance(d) + EvasionRelevance(d)) - K * EnergyShieldRelevance(d),
                              true, true, ratings && d.vitalsKnown };
    return std::nullopt;
}

bool IsCancelledByQueenOfTheForest(const std::string& name) { return name == "Worn Sandals"; }

AfflictionCost CostOfAffliction(const std::string& name, const WeightProfile& p, const PlayerDefenses& d) {
    AfflictionCost cost;
    if (name.empty()) return cost;
    const bool cancellable = IsCancelledByQueenOfTheForest(name);
    cost.cancelled = cancellable && d.hasQueenOfTheForest;
    if (cost.cancelled) return cost;
    cost.weight = TableWeight(p.afflictionWeights, name);
    if (cancellable) cost.known = d.queenKnown || cost.weight == 0.0;
    if (const auto fromDefences = WeightFromDefences(name, d)) {
        cost.isComputed = true;
        cost.computed = fromDefences->weight;
        cost.known = fromDefences->known;
        cost.weight += cost.computed;
    }
    return cost;
}

double AfflictionWeight(const std::string& name, const WeightProfile& p, const PlayerDefenses& d) {
    return CostOfAffliction(name, p, d).weight;
}

double RewardPenalty(const std::string& reward, const WeightProfile& p, const SekhemaResources& r) {
    const double PENALTY = -300.0;   // not a ban
    if (!r.valid) return 0.0;
    if (reward == "Merchant" && r.sacredWater < (int)p.avoidMerchantBelowWater) return PENALTY;
    // The plain Honour shrine only: "Honour Galai" gives a Boon and a cleansing besides.
    if (reward == "Honour"   && r.honourPct  > p.avoidHonourAbovePct)           return PENALTY;
    return 0.0;
}

double RewardWeight(const std::string& reward, const WeightProfile& p, const SekhemaResources& r) {
    return TableWeight(p.rewardWeights, reward) + RewardPenalty(reward, p, r);
}

void ScoreRoom(SekhemaRoom& room, const WeightProfile& p, const PlayerDefenses& d, const SekhemaResources& r) {
    room.typeWeight = RoomTypeWeight(room.roomType, p);
    room.afflictionCost = CostOfAffliction(room.affliction, p, d);
    room.rewardPenalty = RewardPenalty(room.reward, p, r);
    room.rewardWeight = RewardWeight(room.reward, p, r);
    room.score = kRoomScoreBase + room.typeWeight + room.afflictionCost.weight + room.rewardWeight;
}

Risk AfflictionRisk(const std::string& name, const WeightProfile& p, const PlayerDefenses& d) {
    if (name.empty()) return Risk::None;
    const double afflictionWeight = AfflictionWeight(name, p, d);
    if (afflictionWeight >= 0.0) {
        const auto fromDefences = WeightFromDefences(name, d);
        return fromDefences && !fromDefences->known ? Risk::Unknown : Risk::None;
    }
    if (afflictionWeight <= -2000.0) return Risk::Severe;
    if (afflictionWeight <= -300.0)  return Risk::Moderate;
    return Risk::Minor;
}

} // namespace sekhema
