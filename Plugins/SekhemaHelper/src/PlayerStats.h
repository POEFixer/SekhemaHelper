#pragma once
// PlayerStats.h — the player's defences for the build-aware affliction weights.
#include "Model.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"

namespace sekhema {
// From the player's Stats component; all zero without one.
PlayerDefenses ReadDefenses(const PluginSDK::Context* ctx, const PluginSDK::Entity& player);
}
