#pragma once
#include "Settings.h"
#include "HistoryUI.h"
#include "AfflictionIcons.h"

namespace sekhema {
// db/hist may be null (History tab hidden then); icons may be null (no images).
// `liveRunId`: the run being recorded now, -1 for none.
void DrawSettingsPanel(Settings& settings, RunDatabase* db, HistoryUIState* hist,
                       AfflictionIcons* icons, int64_t liveRunId);
}
