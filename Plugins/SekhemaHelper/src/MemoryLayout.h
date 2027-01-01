#pragma once
// MemoryLayout.h — the player's stats for the build-aware affliction scoring (PlayerStats.cpp).
// The trial's memory offsets are the host's (behind ctx->Sekhema: core/sekhema/SekhemaTrialReader).
#include <cstdint>

namespace sekhema {
namespace layout {

// A key is the stat's Stats.dat row + 1. Most patches insert rows: re-derived by the stat's Id
// after every patch (tools/plugin_stat_ids/check.py holds them to the table). Values of PoE2 1.0.1.
constexpr int Stat_Armour              = 236;    // armour, Stats row 235 + 1
constexpr int Stat_MaximumLife         = 240;    // maximum_life, Stats row 239 + 1
constexpr int Stat_EvasionRating       = 277;    // evasion_rating, Stats row 276 + 1
constexpr int Stat_QueenOfTheForest    = 9338;   // movement_speed_is_only_base_+1%_per_x_evasion_rating, Stats row 9337 + 1

// The player's stats stand in containers: the main one (id 0) and, for a weapon set and a
// shapeshift form, one each that holds only the stats the game sent for it. The game takes a stat
// the active container lacks from its parent, and so on up to the main one. These offsets are in no
// memory profile of the host: tools/plugin_private_offsets/check.py compares them with the game's code.
constexpr uintptr_t kActiveContainer = 0x160;   // in the Stats component: pointer to the active container
constexpr uintptr_t kContainerId     = 0xD8;    // int32, 0 for the main container
constexpr uintptr_t kContainerParent = 0xE8;    // pointer; the main container's is no such container
constexpr uintptr_t kContainerStats  = 0xF8;    // std::vector of { int32 key, int32 value }

} // namespace layout
} // namespace sekhema
