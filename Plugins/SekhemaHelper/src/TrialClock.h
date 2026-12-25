#pragma once
// TrialClock.h — the time base of the run timers and the run history: the real time at which
// the run started plus the time played since. The game's pause menu, loading screens and every
// other moment out of the game do not count.
#include <cstdint>

namespace sekhema {

class TrialClock {
public:
    // A run starts now. `wallMs`: the real time (epoch ms), so a stored start is a real date.
    void Restart(uint64_t wallMs) { m_startMs = wallMs; m_playedMs = 0; }

    // Once per frame. `steadyMs`: a clock no time correction moves, so none can bend a duration.
    void Tick(uint64_t steadyMs, bool paused) {
        if (m_lastMs != 0 && steadyMs > m_lastMs && !paused) m_playedMs += steadyMs - m_lastMs;
        m_lastMs = steadyMs;
    }

    uint64_t Now() const { return m_startMs + m_playedMs; }

private:
    uint64_t m_startMs = 0, m_playedMs = 0, m_lastMs = 0;
};

} // namespace sekhema
