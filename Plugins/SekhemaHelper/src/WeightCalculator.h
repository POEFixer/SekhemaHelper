#pragma once
#include "Model.h"
#include "WeightProfiles.h"
#include <string>

namespace sekhema {

double ArmourRelevance(const PlayerDefenses& d);
double EvasionRelevance(const PlayerDefenses& d);
double EnergyShieldRelevance(const PlayerDefenses& d);

double RoomTypeWeight(const std::string& roomType, const WeightProfile& p);
double AfflictionWeight(const std::string& name, const WeightProfile& p, const PlayerDefenses& d);
double RewardWeight(const std::string& reward, const WeightProfile& p, const SekhemaResources& r);

// Whether the weight is, or can be, computed from the player's defences instead of read from
// the profile's table; the Profiles tab says so.
bool IsBuildAwareAffliction(const std::string& name);

double ScoreRoom(const SekhemaRoom& room, const WeightProfile& p,
                 const PlayerDefenses& d, const SekhemaResources& r);

// The severity an AfflictionWeight stands for.
Risk RiskFor(double afflictionWeight, bool hasAffliction);

} // namespace sekhema
