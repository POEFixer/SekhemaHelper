#pragma once
#include "AfflictionCatalog.h"
#include <map>
#include <string>
#include <vector>

namespace sekhema {

// The range a weight can be set to.
inline constexpr float kMaxWeight = 1000000.0f;

struct WeightProfile {
    std::string name;
    std::map<std::string, float> roomTypeWeights;
    std::map<std::string, float> afflictionWeights;
    std::map<std::string, float> rewardWeights;
    float avoidMerchantBelowWater = 120.0f;
    float avoidHonourAbovePct      = 75.0f;
};

inline WeightProfile MakeDefaultProfile() {
    WeightProfile p;
    p.name = "Default";
    p.roomTypeWeights = {
        {"Gauntlet", -1000.0f}, {"Hourglass", -200.0f}, {"Chalice", 0.0f},
        {"Ritual", 0.0f}, {"Escape", 100.0f}, {"Boss", 0.0f},
    };
    p.afflictionWeights = {
        {"Glass Shard", -4000.0f}, {"Ghastly Scythe", -4000.0f}, {"Veiled Sight", -4000.0f},
        {"Myriad Aspersions", -4000.0f}, {"Deceptive Mirror", -4000.0f}, {"Purple Smoke", -4000.0f},
        {"Red Smoke", -4000.0f}, {"Black Smoke", -4000.0f},
        {"Rapid Quicksand", -1000.0f}, {"Deadly Snare", -1000.0f}, {"Forgotten Traditions", -1000.0f},
        {"Season of Famine", -1000.0f}, {"Orb of Negation", -1000.0f}, {"Winter Drought", -1000.0f},
        {"Branded Balbalakh", -1000.0f}, {"Chiselled Stone", -1000.0f}, {"Untouchable", -1000.0f},
        {"Blunt Sword", -1000.0f}, {"Spiked Shell", -1000.0f}, {"Unassuming Brick", -1000.0f},
        {"Costly Aid", -900.0f}, {"Orbala's Leathers", -800.0f}, {"Tradition's Demand", -800.0f},
        {"Chains of Binding", -600.0f}, {"Hungry Fangs", -600.0f},
        {"Death Toll", -400.0f}, {"Worn Sandals", -400.0f}, {"Golden Smoke", -400.0f},
        {"Fiendish Wings", -400.0f}, {"Honed Claws", -400.0f},
        {"Trade Tariff", -300.0f}, {"Spiked Exit", -300.0f}, {"Dark Pit", -300.0f},
        {"Tattered Blindfold", -300.0f}, {"Rusted Mallet", -300.0f},
        {"Suspected Sympathiser", -200.0f}, {"Unquenched Thirst", -200.0f},
        {"Exhausted Wells", -200.0f}, {"Dishonoured Tattoo", -200.0f},
        {"Weakened Flesh", -100.0f}, {"Haemorrhage", -100.0f}, {"Gate Toll", -100.0f},
        {"Leaking Waterskin", -100.0f}, {"Low Rivers", -100.0f},
        // Never read: DynamicAffliction (WeightCalculator.cpp) always computes these four. Worn
        // Sandals above counts unless the player wears Queen of the Forest.
        {"Corrosive Concoction", 0.0f}, {"Iron Manacles", 0.0f}, {"Shattered Shield", 0.0f},
        {"Sharpened Arrowhead", 0.0f},
    };
    p.rewardWeights = {
        {"Large Fountain", 100.0f}, {"Fountain", 50.0f}, {"Honour", 50.0f}, {"Honour Galai", 300.0f},
        {"Boon", 200.0f}, {"Merchant", 20.0f}, {"Pledge to Kochai", 20.0f},
        {"Bronze Key", 50.0f}, {"Silver Key", 100.0f}, {"Gold Key", 200.0f},
        {"Bronze Cache", 30.0f}, {"Silver Cache", 60.0f}, {"Golden Cache", 120.0f},
        {"Curse", -200.0f},
    };
    return p;
}

inline WeightProfile MakeNoHitProfile() {
    WeightProfile p = MakeDefaultProfile();
    p.name = "No-Hit";
    p.roomTypeWeights["Hourglass"] = -1000.0f;
    p.roomTypeWeights["Gauntlet"]  = -200.0f;
    p.afflictionWeights["Death Toll"]        = -500000.0f;
    p.afflictionWeights["Spiked Exit"]       = -600000.0f;
    p.afflictionWeights["Deceptive Mirror"]  = -400000.0f;
    p.afflictionWeights["Glass Shard"]       = -50000.0f;
    p.afflictionWeights["Myriad Aspersions"] = -50000.0f;
    return p;
}

inline std::vector<WeightProfile> DefaultProfiles() {
    return { MakeDefaultProfile(), MakeNoHitProfile() };
}

// Brings a loaded profile up to the current defaults and affliction catalog: weights it lacks
// are filled in, its own stay, and afflictions and rewards no room can have are dropped.
inline void MergeProfileDefaults(WeightProfile& p) {
    WeightProfile base = MakeDefaultProfile();
    for (auto& d : DefaultProfiles())
        if (d.name == p.name) { base = std::move(d); break; }
    for (const auto& kv : base.afflictionWeights) p.afflictionWeights.emplace(kv);
    for (const auto& kv : base.roomTypeWeights)   p.roomTypeWeights.emplace(kv);
    for (const auto& kv : base.rewardWeights)     p.rewardWeights.emplace(kv);
    // The catalog can be newer than the defaults: every affliction gets its row.
    for (const auto& a : kAfflictions) p.afflictionWeights.emplace(a.name, 0.0f);
    for (auto it = p.afflictionWeights.begin(); it != p.afflictionWeights.end(); ) {
        if (!FindAffliction(it->first.c_str()) && !base.afflictionWeights.count(it->first))
            it = p.afflictionWeights.erase(it);
        else
            ++it;
    }
    std::erase_if(p.rewardWeights, [&base](const auto& kv) { return !base.rewardWeights.count(kv.first); });
}

} // namespace sekhema
