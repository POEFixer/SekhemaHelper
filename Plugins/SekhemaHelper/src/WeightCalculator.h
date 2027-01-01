#pragma once
#include "Model.h"
#include "WeightProfiles.h"
#include <optional>
#include <string>

namespace sekhema {

double ArmourRelevance(const PlayerDefenses& d);
double EvasionRelevance(const PlayerDefenses& d);
double EnergyShieldRelevance(const PlayerDefenses& d);

double RoomTypeWeight(const std::string& roomType, const WeightProfile& p);

// What a curse that takes a defence away costs this character; nullopt for every other curse.
struct DefenceWeight {
    double weight = 0.0;                  // never above 0
    bool   fromArmourEvasion = false;     // computed from armour and evasion
    bool   fromEnergyShieldLife = false;  // computed from energy shield and life
    bool   known = false;                 // false: one of these is not known, so the weight can be wrong
};
std::optional<DefenceWeight> WeightFromDefences(const std::string& name, const PlayerDefenses& d);

// Worn Sandals: weighs 0, whatever the profile says, while the player wears that body armour.
bool IsCancelledByQueenOfTheForest(const std::string& name);

// The profile's number; for the curses of WeightFromDefences their computed weight is added to it.
AfflictionCost CostOfAffliction(const std::string& name, const WeightProfile& p, const PlayerDefenses& d);
double AfflictionWeight(const std::string& name, const WeightProfile& p, const PlayerDefenses& d);
// What little Sacred Water or high Honour adds to the weight of the reward it speaks against.
double RewardPenalty(const std::string& reward, const WeightProfile& p, const SekhemaResources& r);
double RewardWeight(const std::string& reward, const WeightProfile& p, const SekhemaResources& r);

// Fills the room's weights and their sum, the score.
void ScoreRoom(SekhemaRoom& room, const WeightProfile& p, const PlayerDefenses& d, const SekhemaResources& r);

// The severity the affliction's weight stands for; None without an affliction.
Risk AfflictionRisk(const std::string& name, const WeightProfile& p, const PlayerDefenses& d);

} // namespace sekhema
