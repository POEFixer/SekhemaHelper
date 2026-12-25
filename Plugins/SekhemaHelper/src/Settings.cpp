#include "Settings.h"
#include <nlohmann/json.hpp>   // resolves to lib/nlohmann/json.hpp via include dir
#include <algorithm>
#include <cmath>

using nlohmann::json;

namespace sekhema {

WeightProfile* Settings::ActiveProfile() {
    for (auto& p : profiles)
        if (p.name == activeProfileName) return &p;
    return profiles.empty() ? nullptr : &profiles.front();
}

// The typed reads below: a missing key or a value of another type keeps `def`.
static bool GetBool(const json& o, const char* key, bool def) {
    const auto it = o.find(key);
    return it != o.end() && it->is_boolean() ? it->get<bool>() : def;
}

static float ToFloat(const json& v, float def, float lo, float hi) {
    if (!v.is_number()) return def;
    const double d = v.get<double>();
    return std::isfinite(d) ? static_cast<float>(std::clamp<double>(d, lo, hi)) : def;
}

static float GetFloat(const json& o, const char* key, float def, float lo, float hi) {
    const auto it = o.find(key);
    return it != o.end() ? ToFloat(*it, def, lo, hi) : def;
}

static std::string GetString(const json& o, const char* key, const std::string& def) {
    const auto it = o.find(key);
    return it != o.end() && it->is_string() ? it->get<std::string>() : def;
}

static ImVec4 GetColor(const json& o, const char* key, const ImVec4& def) {
    const auto it = o.find(key);
    if (it == o.end() || !it->is_array() || it->size() != 4) return def;
    return ImVec4(ToFloat((*it)[0], def.x, 0.0f, 1.0f), ToFloat((*it)[1], def.y, 0.0f, 1.0f),
                  ToFloat((*it)[2], def.z, 0.0f, 1.0f), ToFloat((*it)[3], def.w, 0.0f, 1.0f));
}

static ImVec2 GetPoint(const json& o, const char* key, const ImVec2& def) {
    const auto it = o.find(key);
    if (it == o.end() || !it->is_array() || it->size() != 2) return def;
    return ImVec2(ToFloat((*it)[0], def.x, -100000.0f, 100000.0f), ToFloat((*it)[1], def.y, -100000.0f, 100000.0f));
}

static std::map<std::string, float> GetWeights(const json& o, const char* key) {
    std::map<std::string, float> out;
    const auto it = o.find(key);
    if (it == o.end() || !it->is_object()) return out;
    for (const auto& [name, value] : it->items())
        if (value.is_number()) out[name] = ToFloat(value, 0.0f, -kMaxWeight, kMaxWeight);
    return out;
}

static json ColorToJson(const ImVec4& c) { return json::array({c.x, c.y, c.z, c.w}); }

static json ProfileToJson(const WeightProfile& p) {
    return json{
        {"name", p.name},
        {"roomTypeWeights", p.roomTypeWeights},
        {"afflictionWeights", p.afflictionWeights},
        {"rewardWeights", p.rewardWeights},
        {"avoidMerchantBelowWater", p.avoidMerchantBelowWater},
        {"avoidHonourAbovePct", p.avoidHonourAbovePct},
    };
}

static WeightProfile ProfileFromJson(const json& j) {
    WeightProfile p;
    p.name = GetString(j, "name", {});
    p.roomTypeWeights   = GetWeights(j, "roomTypeWeights");
    p.afflictionWeights = GetWeights(j, "afflictionWeights");
    p.rewardWeights     = GetWeights(j, "rewardWeights");
    p.avoidMerchantBelowWater = GetFloat(j, "avoidMerchantBelowWater", p.avoidMerchantBelowWater, 0.0f, 1000.0f);
    p.avoidHonourAbovePct     = GetFloat(j, "avoidHonourAbovePct", p.avoidHonourAbovePct, 0.0f, 100.0f);
    return p;
}

std::string Settings::ToJson() const {
    json profilesJson = json::array();
    for (const auto& pr : profiles) profilesJson.push_back(ProfileToJson(pr));

    json chestJson = json::array();
    for (const auto& c : chestTypes)
        chestJson.push_back(json{{"id", c.id}, {"show", c.show},
                                 {"highlight", c.highlight}, {"color", ColorToJson(c.color)}});

    const json root = {
        {"drawBestPath", drawBestPath},
        {"frameThickness", frameThickness},
        {"bestPathColor", ColorToJson(bestPathColor)},
        {"dashboardVisible", dashboardVisible},
        {"dashboardAutoShow", dashboardAutoShow},
        {"dashboardPos", json::array({dashboardPos.x, dashboardPos.y})},
        {"toggleVk", toggleVk},
        {"timerOverlayEnabled", timerOverlayEnabled},
        {"timerOverlayPos", json::array({timerOverlayPos.x, timerOverlayPos.y})},
        {"timerShowFloorLine", timerShowFloorLine},
        {"timerShowRoomLine", timerShowRoomLine},
        {"timerDebugLog", timerDebugLog},
        {"activeProfileName", activeProfileName},
        {"profiles", profilesJson},
        {"showPortals", showPortals}, {"showLevers", showLevers},
        {"showCrystals", showCrystals}, {"showChests", showChests},
        {"portalColor", ColorToJson(portalColor)}, {"leverColor", ColorToJson(leverColor)},
        {"crystalColor", ColorToJson(crystalColor)},
        {"poiRadius", poiRadius},
        {"chestRadius", chestRadius},
        {"showChestLabels", showChestLabels},
        {"chestTypes", chestJson},
    };
    return root.dump(2, ' ', false, json::error_handler_t::replace);
}

// The chest types of a saved list, in its order: unknown ids and repeats are dropped, types
// missing from it (added in an update) follow with `rest`'s settings.
template <typename ReadOne>
static std::vector<ChestTypeSetting> ReadChestTypes(const json& list, const std::vector<ChestTypeSetting>& rest,
                                                    ReadOne&& readOne) {
    std::vector<ChestTypeSetting> out;
    const auto have = [&out](const std::string& id) {
        return std::any_of(out.begin(), out.end(), [&id](const ChestTypeSetting& c) { return c.id == id; });
    };
    for (const auto& entry : list) {
        if (!entry.is_object()) continue;
        const std::string id = GetString(entry, "id", {});
        const ChestTypeInfo* info = FindChestTypeInfo(id);
        if (info && !have(id)) out.push_back(readOne(entry, *info));
    }
    for (const auto& def : rest)
        if (!have(def.id)) out.push_back(def);
    return out;
}

bool Settings::FromJson(const std::string& text) {
    const json root = json::parse(text, nullptr, /*allow_exceptions*/false);
    if (!root.is_object()) return false;

    drawBestPath     = GetBool(root, "drawBestPath", drawBestPath);
    frameThickness   = GetFloat(root, "frameThickness", frameThickness, 1.0f, 6.0f);
    bestPathColor    = GetColor(root, "bestPathColor", bestPathColor);
    dashboardVisible = GetBool(root, "dashboardVisible", dashboardVisible);
    dashboardAutoShow= GetBool(root, "dashboardAutoShow", dashboardAutoShow);
    dashboardPos     = GetPoint(root, "dashboardPos", dashboardPos);
    if (const auto it = root.find("toggleVk"); it != root.end() && it->is_number_integer())
        if (const long long vk = it->get<long long>(); vk >= 0 && vk <= 0xFF) toggleVk = static_cast<int>(vk);
    timerOverlayEnabled = GetBool(root, "timerOverlayEnabled", timerOverlayEnabled);
    timerOverlayPos    = GetPoint(root, "timerOverlayPos", timerOverlayPos);
    timerShowFloorLine = GetBool(root, "timerShowFloorLine", timerShowFloorLine);
    timerShowRoomLine  = GetBool(root, "timerShowRoomLine", timerShowRoomLine);
    timerDebugLog      = GetBool(root, "timerDebugLog", timerDebugLog);
    activeProfileName  = GetString(root, "activeProfileName", activeProfileName);

    if (const auto it = root.find("profiles"); it != root.end() && it->is_array()) {
        std::vector<WeightProfile> loaded;
        for (const auto& pj : *it)
            if (pj.is_object() && !GetString(pj, "name", {}).empty()) loaded.push_back(ProfileFromJson(pj));
        if (!loaded.empty()) profiles = std::move(loaded);
    }

    showPortals  = GetBool(root, "showPortals", showPortals);
    showLevers   = GetBool(root, "showLevers", showLevers);
    showCrystals = GetBool(root, "showCrystals", showCrystals);
    showChests   = GetBool(root, "showChests", showChests);
    portalColor  = GetColor(root, "portalColor", portalColor);
    leverColor   = GetColor(root, "leverColor", leverColor);
    crystalColor = GetColor(root, "crystalColor", crystalColor);
    poiRadius    = GetFloat(root, "poiRadius", poiRadius, 4.0f, 20.0f);
    chestRadius     = GetFloat(root, "chestRadius", chestRadius, 2.0f, 16.0f);
    showChestLabels = GetBool(root, "showChestLabels", showChestLabels);

    if (const auto it = root.find("chestTypes"); it != root.end() && it->is_array() && !it->empty()) {
        chestTypes = ReadChestTypes(*it, DefaultChestTypes(), [](const json& e, const ChestTypeInfo& info) {
            return ChestTypeSetting{ info.id, GetBool(e, "show", info.defaultShow),
                                     GetBool(e, "highlight", info.defaultHighlight),
                                     GetColor(e, "color", info.defaultColor) };
        });
    } else if (const auto legacy = root.find("chestOrder"); legacy != root.end() && legacy->is_array()) {
        // A file older than the per-type settings: its order stays, its enabled types become the
        // highlighted ones, the rest is default.
        std::vector<ChestTypeSetting> rest = DefaultChestTypes();
        for (auto& c : rest) c.highlight = false;
        chestTypes = ReadChestTypes(*legacy, rest, [](const json& e, const ChestTypeInfo& info) {
            return ChestTypeSetting{ info.id, info.defaultShow, GetBool(e, "enabled", false), info.defaultColor };
        });
    }
    return true;
}

} // namespace sekhema
