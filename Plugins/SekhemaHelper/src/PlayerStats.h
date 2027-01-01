#pragma once
// PlayerStats.h — the player's defences for the build-aware affliction weights.
#include "Model.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include <cstdint>

namespace sekhema {
// Life and energy shield from the entity, the rest from its Stats component.
PlayerDefenses ReadDefenses(const PluginSDK::Context* ctx, const PluginSDK::Entity& player);

// Carries each value over a short gap (the entity or a stat container unreadable for a few ticks),
// so the advice does not jump. After a longer gap it is not known.
class DefenseMemory {
public:
    static constexpr uint64_t kHoldMs = 3000;
    PlayerDefenses Update(PlayerDefenses now, uint64_t nowMs);
private:
    PlayerDefenses m_last;   // each value as last read
    uint64_t m_vitalsMs = 0, m_armourMs = 0, m_evasionMs = 0, m_queenMs = 0;
};
}
