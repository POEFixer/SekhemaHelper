#pragma once
// MapOverlay.h — draw best-path frames + risk dots on the in-game trial map.
#include "Model.h"
#include "Settings.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"

namespace sekhema {
// Draws onto the foreground draw list over the trial map. `panel` = the resolved
// SekhemasTrialMapPanel. No-op where ComputeScreenRect fails (map closed).
void DrawMapOverlay(const SekhemaFloor& floor, const Settings& s,
                    const PluginSDK::Context* ctx, uintptr_t panel);

// Whether the room-widget container `layersC` has the floor's shape: at least one
// child per layer, each with at least as many children as that layer has rooms,
// and some layer with two or more rooms. DrawMapOverlay draws nothing otherwise
// (a panel whose inner layout moved with a patch must not frame other widgets).
bool LayersMatchFloor(const PluginSDK::Context* ctx, uintptr_t layersC, const SekhemaFloor& floor);
}
