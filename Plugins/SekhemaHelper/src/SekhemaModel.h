#pragma once
// SekhemaModel.h — the live trial floor (room graph, choices, contents) of a trial map panel.
#include "Model.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"

namespace sekhema {

struct SekhemaReader {
    // Reads through ctx->Sekhema, which holds the offsets and their fail-closed bounds. An empty
    // floor (structurePresent and valid false) when no floor resolves: no trial panel, offsets a
    // patch moved, or refused reads.
    static SekhemaFloor Read(uintptr_t panelAddr, const PluginSDK::Context* ctx);
};

} // namespace sekhema
