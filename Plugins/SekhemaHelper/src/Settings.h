#pragma once
#include "WeightProfiles.h"
#include "ChestTypes.h"
#include <imgui.h>          // ImVec2/ImVec4 POD types only
#include <string>
#include <utility>
#include <vector>

namespace sekhema {

struct ChestTypeSetting {
    std::string id;                              // ChestTypeInfo::id
    bool        show      = true;
    bool        highlight = false;               // a white ring around every chest of the type
    ImVec4      color{1.0f, 0.85f, 0.3f, 1.0f};  // of the circle
};

inline std::vector<ChestTypeSetting> DefaultChestTypes() {
    std::vector<ChestTypeSetting> v;
    size_t n = 0;
    const ChestTypeInfo* reg = ChestTypeRegistry(n);
    v.reserve(n);
    for (size_t i = 0; i < n; ++i)
        v.push_back({reg[i].id, reg[i].defaultShow, reg[i].defaultHighlight, reg[i].defaultColor});
    return v;
}

struct Settings {
    // display
    bool   drawBestPath     = true;
    float  frameThickness   = 2.5f;
    ImVec4 bestPathColor    = {0.20f, 0.85f, 1.00f, 1.00f};
    bool   dashboardVisible = true;
    bool   dashboardAutoShow= true;
    // dashboardPos and timerOverlayPos are the window positions of a host older than POEFixer
    // 366, only read now: they seed the host's window store once (InfoWindowOptions::legacyPos)
    // and place the windows on such a host. Saved unchanged.
    ImVec2 dashboardPos     = {40.0f, 120.0f};
    int    toggleVk         = 0x76; // VK_F7; 0 = no hotkey

    // timers (run / floor / room overlay + tracker diagnostics)
    bool   timerOverlayEnabled = true;
    ImVec2 timerOverlayPos     = {40.0f, 40.0f};   // see dashboardPos
    bool   timerShowFloorLine  = true;
    bool   timerShowRoomLine   = true;
    bool   timerDebugLog       = false;

    // profiles
    std::string activeProfileName = "Default";
    std::vector<WeightProfile> profiles = DefaultProfiles();

    // overlays
    bool   showPortals = true, showLevers = true, showCrystals = true, showChests = true;
    ImVec4 portalColor = {0.85f,0.45f,1.0f,1.0f}, leverColor = {1.0f,0.8f,0.2f,1.0f};
    ImVec4 crystalColor= {0.3f,1.0f,0.9f,1.0f};
    float  poiRadius = 9.0f;        // crystals / portals / levers
    float  chestRadius     = 6.0f;
    bool   showChestLabels = true;
    std::vector<ChestTypeSetting> chestTypes = DefaultChestTypes();

    WeightProfile* ActiveProfile();

    // The settings as the text of config/settings.json (SettingsFile.h), and back. A value of
    // another type than its setting's, or one no control could set, costs only itself.
    // FromJson: false when the text is no JSON object; nothing changed then.
    std::string ToJson() const;
    bool FromJson(const std::string& text);

    // Reconciles saved profiles with the current defaults and affliction catalog (new weights
    // and new game-patch afflictions appear, stale names drop).
    void MergeDefaults() { for (auto& p : profiles) MergeProfileDefaults(p); }
};

} // namespace sekhema
