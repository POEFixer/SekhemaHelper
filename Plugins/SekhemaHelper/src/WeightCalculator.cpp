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

double AfflictionWeight(const std::string& name, const WeightProfile& p, const PlayerDefenses& d) {
    if (name.empty()) return 0.0;
    if (d.hasQueenOfTheForest && IsCancelledByQueenOfTheForest(name)) return 0.0;
    const double number = TableWeight(p.afflictionWeights, name);
    const auto fromDefences = WeightFromDefences(name, d);
    return fromDefences ? number + fromDefences->weight : number;
}

double RewardWeight(const std::string& reward, const WeightProfile& p, const SekhemaResources& r) {
    double base = TableWeight(p.rewardWeights, reward);
    if (!r.valid) return base;
    const double SUPPRESS = 300.0;   // a penalty, not a ban
    if (reward == "Merchant" && r.sacredWater < (int)p.avoidMerchantBelowWater) base -= SUPPRESS;
    // The plain Honour shrine only: "Honour Galai" gives a Boon and a cleansing besides.
    if (reward == "Honour"   && r.honourPct  > p.avoidHonourAbovePct)           base -= SUPPRESS;
    return base;
}

double ScoreRoom(const SekhemaRoom& room, const WeightProfile& p,
                 const PlayerDefenses& d, const SekhemaResources& r) {
    double s = kRoomScoreBase;
    s += RoomTypeWeight(room.roomType, p);
    s += AfflictionWeight(room.affliction, p, d);
    s += RewardWeight(room.reward, p, r);
    return s;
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
