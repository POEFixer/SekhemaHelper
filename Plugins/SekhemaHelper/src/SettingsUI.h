#pragma once
#include "Settings.h"
#include "Model.h"
#include "HistoryUI.h"
#include "AfflictionIcons.h"

namespace sekhema {
// db/hist may be null (History tab hidden then); icons may be null (no images).
// `liveRunId`: the run being recorded now, -1 for none. `defenses`: of the character in
// the game, as last read in a Trial; null before its first one.
void DrawSettingsPanel(Settings& settings, RunDatabase* db, HistoryUIState* hist,
                       AfflictionIcons* icons, int64_t liveRunId, const PlayerDefenses* defenses);
}
