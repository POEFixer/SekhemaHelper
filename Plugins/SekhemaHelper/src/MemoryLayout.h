#pragma once
// MemoryLayout.h — the player stat keys of the build-aware affliction scoring (PlayerStats.cpp).
// The trial's memory offsets are the host's (behind ctx->Sekhema: core/sekhema/SekhemaTrialReader).

namespace sekhema {
namespace layout {

// A key is the stat's Stats.dat row + 1. Most patches insert rows: re-derived by the stat's Id
// after every patch (tools/plugin_stat_ids/check.py holds them to the table). Values of PoE2 1.0.1.
constexpr int Stat_Armour              = 236;    // armour, Stats row 235 + 1
constexpr int Stat_MaximumLife         = 240;    // maximum_life, Stats row 239 + 1
constexpr int Stat_MaximumEnergyShield = 242;    // maximum_energy_shield, Stats row 241 + 1
constexpr int Stat_EvasionRating       = 277;    // evasion_rating, Stats row 276 + 1
constexpr int Stat_QueenOfTheForest    = 9338;   // movement_speed_is_only_base_+1%_per_x_evasion_rating, Stats row 9337 + 1

} // namespace layout
} // namespace sekhema
