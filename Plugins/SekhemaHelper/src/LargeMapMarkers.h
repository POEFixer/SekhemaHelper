#pragma once
// LargeMapMarkers.h — the trial's objects and the crystal route on the large map and minimap.
#include "EntityScanner.h"
#include "HazardRoute.h"
#include "Settings.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"

namespace sekhema {
// Draws on whichever of the two maps is visible, on the background draw list (over the game,
// under the menu and every window).
void DrawLargeMapMarkers(const TrialEntities& ents, const CrystalRoute& route,
                         const Settings& s, const PluginSDK::Context* ctx);
}
