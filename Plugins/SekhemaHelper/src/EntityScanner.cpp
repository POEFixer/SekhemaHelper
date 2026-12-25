#include "EntityScanner.h"

#include <optional>
#include <string>

namespace sekhema {

// Entity paths are ASCII.
static std::string Narrow(const std::wstring& w) {
    std::string s; s.reserve(w.size());
    for (wchar_t c : w) s.push_back(c < 0x80 ? static_cast<char>(c) : '?');
    return s;
}
static bool Has(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}

// "(Bronze|Silver|Gold)Chest<Content>[123]?" in the last path segment, and the BurialChamber
// breakables (ChestTypes.h).
static bool ParseChest(const std::string& path, int& tier, int& quality, std::string& content) {
    size_t slash = path.find_last_of('/');
    std::string seg = (slash == std::string::npos) ? path : path.substr(slash + 1);
    const char* tiers[3] = { "Bronze", "Silver", "Gold" };
    for (int t = 0; t < 3; ++t) {
        std::string pref = std::string(tiers[t]) + "Chest";
        if (seg.size() >= pref.size() && seg.compare(0, pref.size(), pref) == 0) {
            tier = t + 1;
            quality = 0;
            content = seg.substr(pref.size());
            if (!content.empty() && content.back() >= '1' && content.back() <= '3') {
                quality = content.back() - '0';
                content.pop_back();
            }
            return true;
        }
    }
    if (seg.rfind("BurialChamber", 0) == 0) {
        tier = 0; quality = 0; content = "Burial";
        return true;
    }
    return false;
}

// One shared state of a door's StateMachine: `stateIdx` is its place in the object's
// define_shared_state list ("activate; open;" -> activate 0, open 1). No value when it cannot
// be read.
static std::optional<bool> ReadDoorState(const PluginSDK::Context* ctx, uintptr_t sm, int stateIdx) {
    uint64_t v = 0;
    if (!sm || stateIdx < 0 || !ctx->Sekhema.GetStateMachineValue(sm, stateIdx, v)) return std::nullopt;
    return v != 0;
}

// The trial's doors. PoE2 reuses the room templates of PoE1's Sanctum league, so both object
// families appear. stateIdx is that of "open"; the comments list the object's shared states
// (its .ot file).
struct DoorDef { const char* sub; DoorKind kind; int stateIdx; const char* name; };
static const DoorDef kDoorDefs[] = {
    { "Sanctum/Objects/SanctumRoomSelectorDoor", DoorKind::Selector,   0, "Selector"   }, // open;wall
    { "Sanctum/Objects/SanctumLogicDoor",        DoorKind::Completion, 1, "Logic"      }, // activate;open
    { "Sanctum/Objects/FloorTransitionDoor",     DoorKind::Transition, 1, "Transition" }, // door_opened;open
    { "KethAscendancy/Objects/KethDoor",         DoorKind::Completion, 0, "Keth"       }, // open
    // The Escape room's exit gate: opens when every crystal is active (SanctumAirlocks.dat).
    { "Objects/SanctumAirlockBlocker",           DoorKind::Completion, 0, "Airlock"    }, // sanctum_completed
};

// The floors' bosses by their MonsterVarieties path. Floor 3 leaves out the Shakari minions
// (the same display name, "Ashar") and the map boss ShakariDuo.
static bool IsFloorBossPath(const std::string& path, int floorNum) {
    switch (floorNum) {
    case 1: return Has(path, "Monsters/SaltGolem/SaltGolemBoss");
    case 2: return Has(path, "MarakethSanctumTrial/Boss/SentinelMaceBoss")
              || Has(path, "MarakethSanctumTrial/Boss/SentinelUnarmedBoss");
    case 3: return Has(path, "MarakethSanctumTrial/Boss/Shakari/Shakari")
              && !Has(path, "ShakariMinion") && !Has(path, "ShakariDuo");
    case 4: return Has(path, "Monsters/ApparitionBoss/SilentSpiresApparition");
    default: return false;
    }
}

TrialEntities ScanTrialEntities(const PluginSDK::Context* ctx,
                                const std::vector<PluginSDK::Entity>& entities,
                                float playerGridX, float playerGridY, float maxDist,
                                int floorNum) {
    TrialEntities out;
    if (!ctx) return out;
    const float maxDistSq = maxDist * maxDist;

    const auto classify = [&](const PluginSDK::Entity& e) {
        if (!e.IsValid) return;
        std::string path = Narrow(e.Path);
        if (path.empty()) return;

        TrialMarker m;
        m.gridX = e.GridPositionX; m.gridY = e.GridPositionY; m.worldZ = e.TerrainHeight;
        m.entityId = e.Id;

        // Before the radius cap: doors seal the room region, closed ones also from afar, and
        // bosses drive the run tracker.
        for (const auto& dd : kDoorDefs) {
            if (Has(path, dd.sub)) {
                TrialDoor td;
                td.entityId = e.Id; td.kind = dd.kind; td.debugName = dd.name;
                td.gridX = m.gridX; td.gridY = m.gridY;
                const std::optional<bool> open = ReadDoorState(ctx, e.Components.StateMachine, dd.stateIdx);
                td.known = open.has_value();
                td.open = open.value_or(false);
                out.doors.push_back(td);
                return;
            }
        }

        if (floorNum >= 1 && floorNum <= 4 && IsFloorBossPath(path, floorNum)) {
            TrialBoss b;
            b.entityId = e.Id; b.hp = e.CurrentHP; b.maxHp = e.MaxHP;
            b.alive = e.MaxHP <= 0 || e.CurrentHP > 0;
            b.gridX = m.gridX; b.gridY = m.gridY;
            out.bosses.push_back(b);
            return;
        }

        if (maxDist > 0.0f) {
            float dx = m.gridX - playerGridX, dy = m.gridY - playerGridY;
            if (dx * dx + dy * dy > maxDistSq) return;
        }

        auto used = [&]() -> bool {
            // -1 (cannot be read) counts as not used: only a sure "used" drops a marker.
            uintptr_t sm = e.Components.StateMachine;
            return sm && ctx->Sekhema.GetRoomUsedFlag(sm) == 1;
        };

        if (Has(path, "Hazards/HourglassLethal")) {
            if (!used()) out.crystals.push_back(m);
        } else if (Has(path, "/MarakethSanctum/")) {
            int tier = 0, quality = 0; std::string content;
            if (ParseChest(path, tier, quality, content)) {
                bool opened = e.Components.Chest
                              && ctx->Components.ReadChest(e.Components.Chest).IsOpened;
                if (!opened) {
                    m.chestTier = tier;
                    m.quality = quality; m.label = content;
                    out.chests.push_back(m);
                }
            }
        } else if (Has(path, "MarakethSanctumTrial/Hazards/PortalPlatform")) {
            if (!used()) out.portals.push_back(m);
        } else if (Has(path, "Sanctum/Objects/SanctumGenericLever")) {
            if (!used()) out.levers.push_back(m);
        }
    };
    for (const PluginSDK::Entity& e : entities) classify(e);

    return out;
}

} // namespace sekhema
