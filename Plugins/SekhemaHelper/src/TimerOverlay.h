#pragma once
// TimerOverlay.h — the run / floor / room timer window, shown in a trial and for a short while
// after a completed run. An informational window of the host (ctx()->Overlay), which places it
// and draws its gear menu; the menu's Close clears s.timerOverlayEnabled.
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "RunTracker.h"
#include "Settings.h"

namespace sekhema {

void DrawTimerOverlay(const PluginSDK::OverlayService& overlay, const RunTracker::Overlay& ov,
                      Settings& s, uint64_t nowMs);

} // namespace sekhema
