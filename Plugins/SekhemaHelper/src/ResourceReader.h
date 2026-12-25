#pragma once
// ResourceReader.h — Honour / Sacred Water / keys from the trial UI.
#include "Model.h"
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include <cstdint>
#include <string>

namespace sekhema {

// Where the game's resource bar was found among the children of its parent element. One per
// reading thread, kept between reads.
struct ResourceBarMemo {
    int      index = 13;         // its place on a fresh client (PoE2 0.5 and 1.0)
    uint64_t nextSearchMs = 0;   // no search of all children before this time
};

// Reads the live resources via ctx->Ui. `valid` is set only when the bar is found (told by
// its content, not by its place); otherwise every value stays 0. `nowMs`: any steady clock.
SekhemaResources ReadResources(const PluginSDK::Context* ctx, ResourceBarMemo& memo, uint64_t nowMs);

// "[Honour]: <white>{812/1000}" -> 812 and 1000. False when the text has no such pair.
bool ParseHonour(const std::string& text, int& current, int& maximum);

} // namespace sekhema
