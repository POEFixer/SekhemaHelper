#include "PlayerStats.h"
#include "MemoryLayout.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <vector>

namespace sekhema {
namespace {

constexpr int kWanted[] = { layout::Stat_Armour, layout::Stat_EvasionRating, layout::Stat_QueenOfTheForest };
using WantedStats = std::array<std::optional<int>, std::size(kWanted)>;

struct StatLine { int32_t key, value; };

void TakeIfMissing(WantedStats& stats, int key, int value) {
    for (size_t i = 0; i < stats.size(); ++i)
        if (kWanted[i] == key && !stats[i]) stats[i] = value;
}

// False for a list that cannot be read: not the same as an empty one.
bool ReadLines(const PluginSDK::MemoryService& memory, uintptr_t container, std::vector<StatLine>& lines) {
    constexpr size_t kMaxLines = 5000;
    uintptr_t ends[2] = {};
    if (!memory.Read(container + layout::kContainerStats, ends, sizeof(ends)) || ends[1] < ends[0]) return false;
    const uintptr_t bytes = ends[1] - ends[0];
    if (bytes % sizeof(StatLine) != 0 || bytes / sizeof(StatLine) > kMaxLines) return false;
    lines.resize(bytes / sizeof(StatLine));
    return lines.empty() || memory.Read(ends[0], lines.data(), bytes);
}

// Fills what `stats` lacks from the containers, the active one first, as the game looks a stat up.
// True when the main container was reached: what is still missing then is a real 0. Otherwise `stats`
// stays as it was, because a broken way up does not tell which value counts.
bool InheritMissing(const PluginSDK::MemoryService& memory, uintptr_t statsAddr, WantedStats& stats) {
    constexpr int kMaxContainers = 4;   // the game has at most three in a row: form, weapon set, main
    WantedStats found = stats;
    std::vector<StatLine> lines;
    uintptr_t at = statsAddr + layout::kActiveContainer;
    for (int step = 0; step < kMaxContainers; ++step) {
        uintptr_t container = 0;
        int32_t id = 0;
        if (!memory.Read(at, &container, sizeof(container)) || !container ||
            !memory.Read(container + layout::kContainerId, &id, sizeof(id)) || !ReadLines(memory, container, lines))
            return false;
        for (const StatLine& line : lines) TakeIfMissing(found, line.key, line.value);
        if (id == 0) {
            // Every character has life here: without it this is not the main container.
            const bool isMain = std::any_of(lines.begin(), lines.end(), [](const StatLine& line) {
                return line.key == layout::Stat_MaximumLife && line.value > 0; });
            if (isMain) stats = found;
            return isMain;
        }
        at = container + layout::kContainerParent;
    }
    return false;
}

} // namespace

PlayerDefenses ReadDefenses(const PluginSDK::Context* ctx, const PluginSDK::Entity& player) {
    PlayerDefenses d;
    if (!ctx) return d;

    // No character has a maximum life of 0: that is an entity without its Life component.
    if (player.MaxHP > 0) {
        d.vitalsKnown = true;
        d.life = player.MaxHP;
        d.energyShield = (std::max)(player.MaxES, 0);
    }

    const uintptr_t statsAddr = player.Components.Stats;
    if (!statsAddr) return d;

    // The Items lines are the active container's. The Buffs lines can hold the same totals with
    // other values, so the two are never added up.
    WantedStats stats;
    for (const auto& s : ctx->Components.EnumerateStats(statsAddr))
        if (s.Source == PluginSDK::StatSource::Items) TakeIfMissing(stats, s.Key, s.Value);
    const bool missing = std::any_of(stats.begin(), stats.end(), [](const auto& s) { return !s; });
    const bool allRead = !missing || InheritMissing(ctx->Memory, statsAddr, stats);

    const auto& [armour, evasion, queen] = stats;
    d.armourKnown  = armour || allRead;
    d.evasionKnown = evasion || allRead;
    d.queenKnown   = queen || allRead;
    d.armour  = (std::max)(armour.value_or(0), 0);
    d.evasion = (std::max)(evasion.value_or(0), 0);
    d.hasQueenOfTheForest = queen.value_or(0) > 0;
    return d;
}

PlayerDefenses DefenseMemory::Update(PlayerDefenses now, uint64_t nowMs) {
    const auto carry = [&](bool PlayerDefenses::* known, uint64_t& readMs, auto... values) {
        if (now.*known) {
            readMs = nowMs;
            m_last.*known = true;
            ((m_last.*values = now.*values), ...);
        } else if (m_last.*known && nowMs - readMs <= kHoldMs) {
            now.*known = true;
            ((now.*values = m_last.*values), ...);
        }
    };
    carry(&PlayerDefenses::vitalsKnown, m_vitalsMs, &PlayerDefenses::life, &PlayerDefenses::energyShield);
    carry(&PlayerDefenses::armourKnown, m_armourMs, &PlayerDefenses::armour);
    carry(&PlayerDefenses::evasionKnown, m_evasionMs, &PlayerDefenses::evasion);
    carry(&PlayerDefenses::queenKnown, m_queenMs, &PlayerDefenses::hasQueenOfTheForest);
    return now;
}

} // namespace sekhema
