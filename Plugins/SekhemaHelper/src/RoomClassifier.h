#pragma once
// RoomClassifier.h — room type, affliction and reward from the DAT references of a floor's
// contents (table path, row id, row name, as ctx->Sekhema.Content() gives them). SDK-free.
#include "Model.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace sekhema {

inline std::string LowerCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
    return s;
}
inline bool HasSub(const std::string& hay, const char* needle) {
    return hay.find(needle) != std::string::npos;
}
inline bool HasSubI(const std::string& hay, const char* needle) {
    return LowerCopy(hay).find(LowerCopy(needle)) != std::string::npos;
}
inline std::vector<std::string> SplitOn(const std::string& s, char sep) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur.push_back(c); }
    out.push_back(cur);
    return out;
}

// "Caverns_Arena_03" -> "Arena" -> "Hourglass"; any other token is the type itself.
inline std::string ExtractRoomType(const std::string& id) {
    auto parts = SplitOn(id, '_');
    if (parts.size() < 2) return "";
    const std::string& tok = parts[1];
    if (tok == "Arena")   return "Hourglass";
    if (tok == "Lair")    return "Chalice";
    if (tok == "Explore") return "Escape";
    return tok; // Ritual / Gauntlet / Boss already match their display name
}

// The floor tilesets in SanctumFloors.dat order: floor N is kFloorTilesets[N - 1]. The
// names are identities (run history, floor labels); Text.h shows them as text.
inline constexpr const char* kFloorTilesets[] = { "Caverns", "Ruins", "Depths", "Abyss" };

// 1..4, 0 for anything else.
inline int FloorNumFromTileset(const std::string& t) {
    for (int i = 0; i < 4; ++i)
        if (t == kFloorTilesets[i]) return i + 1;
    return 0;
}

// The first match wins, so the order matters. "" when nothing matches (weight 0). Every name
// returned here needs a row in MakeDefaultProfile's rewardWeights and a text (I18nKeys.h).
inline std::string MapReward(const std::string& id) {
    std::string s = LowerCopy(id);
    if (HasSub(s, "key"))
        return HasSub(s, "gold") ? "Gold Key" : HasSub(s, "silver") ? "Silver Key" : "Bronze Key";
    if (HasSub(s, "chest") || HasSub(s, "cache"))
        return HasSub(s, "gold") ? "Golden Cache" : HasSub(s, "silver") ? "Silver Cache" : "Bronze Cache";
    if (HasSub(s, "water") || HasSub(s, "fountain"))
        return (HasSub(s, "legend") || HasSub(s, "major") || HasSub(s, "large")) ? "Large Fountain" : "Fountain";
    if (HasSub(s, "merchant")) return "Merchant";
    if (HasSub(s, "pledge"))   return "Pledge to Kochai";
    if (HasSub(s, "honor") || HasSub(s, "honour")) return "Honour";
    if (HasSub(s, "boon"))     return "Boon";
    if (HasSub(s, "curse"))    return "Curse";
    // TreasureLegendRandom is the shrine the game calls "Honour Galai": it restores Honour,
    // gives a random Boon and cleanses a random Affliction.
    if (HasSub(s, "random"))   return "Honour Galai";
    return "";
}

// Applies one content reference to the room: SanctumPersistentEffects gives the affliction,
// SanctumRooms the reward (a "Treasure" row) or the room type; other tables are ignored. The
// host reads both id and name whatever the table, and rowName of a SanctumRooms row can be
// noise. `outFloorTileset` (optional) takes the first SanctumRooms id prefix ("Depths_..." ->
// "Depths").
void ClassifyFk(SekhemaRoom& room, const std::string& tablePath,
                const std::string& rowId, const std::string& rowName,
                std::string* outFloorTileset = nullptr);

} // namespace sekhema
