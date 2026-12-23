#pragma once
// MemoryLayout.h — the plugin's remaining game-data constants. The raw memory
// offsets that used to live here (FloorData walk, DAT FK fields, StateMachine
// bytes, UI-leaf StringId) moved host-side: GameLibrary offset headers read via
// ctx->Sekhema / ctx->Ui (core/sekhema/SekhemaTrialReader). On a client patch,
// fix offsets THERE — the host reader keeps the fail-closed bounds. What stays
// plugin-side is pure policy: the player stat dictionary keys the build-aware
// affliction scoring matches against ctx->Entities stat enumeration.

namespace sekhema {
namespace layout {

// ── Player stat dictionary keys (1-based; spec Appendix C) ────────────────────
// Runtime stat id = Stats.dat row + 1, re-derived by the stat's Id after every patch
// (tools/plugin_stat_ids/check.py holds them to the table). PoE2 1.0.1 (23.12.2026 unpack);
// the last one was 9337 on 1.0.
constexpr int Stat_Armour              = 236;    // armour, Stats row 235 + 1
constexpr int Stat_MaximumLife         = 240;    // maximum_life, Stats row 239 + 1
constexpr int Stat_MaximumEnergyShield = 242;    // maximum_energy_shield, Stats row 241 + 1
constexpr int Stat_EvasionRating       = 277;    // evasion_rating, Stats row 276 + 1
constexpr int Stat_QueenOfTheForest    = 9338;   // movement_speed_is_only_base_+1%_per_x_evasion_rating, Stats row 9337 + 1

} // namespace layout
} // namespace sekhema
