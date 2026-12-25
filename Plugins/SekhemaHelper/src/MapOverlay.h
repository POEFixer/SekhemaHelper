#pragma once
// MapOverlay.h — best-path frames and affliction risk dots on the game's trial map.
#include "Model.h"
#include "Settings.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include <vector>

namespace sekhema {
// Draws onto the background draw list (over the trial map, under every window). `panel` =
// the resolved SekhemasTrialMapPanel; nothing is drawn while it is closed.
void DrawMapOverlay(const SekhemaFloor& floor, const Settings& s,
                    const PluginSDK::Context* ctx, uintptr_t panel);

// Whether the room-widget container `layersC` has the floor's shape: at least one
// child per layer, each with at least as many children as that layer has rooms,
// and some layer with two or more rooms. DrawMapOverlay draws nothing otherwise
// (a panel whose inner layout moved with a patch must not frame other widgets).
// `layers` (optional) receives each layer's widget container.
bool LayersMatchFloor(const PluginSDK::Context* ctx, uintptr_t layersC, const SekhemaFloor& floor,
                      std::vector<uintptr_t>* layers = nullptr);
}
