#include "RunTracker.h"

#include <algorithm>

namespace sekhema {

// A tracked boss that is out of the entity list for this long counts as dead (covers
// despawn-on-death; Zarokh phase blinks are shorter) ...
static constexpr uint64_t kBossAbsenceMs = 5000;
// ... counting only the time the player is this near (grid cells) to its last place: an
// entity also leaves the list about 100 cells away from the player.
static constexpr float kBossAbsenceRange = 80.0f;
// The most one tick adds to that time (a tick is 150 ms; between two ticks with an unread
// floor nobody looked).
static constexpr uint64_t kMaxTickMs = 1000;
// A graph that disagrees with the floor's is a bad read until it has read the same
// for this long; then it is the truth.
static constexpr uint64_t kGraphDriftMs = 2000;

TrackerEvent RunTracker::Ev(TrackerEvent::Type t, uint64_t atMs) const {
    TrackerEvent e;
    e.type = t; e.atMs = atMs;
    e.floorNum = m_floorNum; e.floorName = m_floorName;
    return e;
}

void RunTracker::OpenRoom(std::vector<TrackerEvent>& out, int layer, int idx,
                          const TrackerRoomInfo& info, bool isBoss, bool atFloorStart,
                          uint64_t atMs) {
    m_roomOpen = true; m_roomCleared = false; m_roomIsBoss = isBoss;
    m_roomAtFloorStart = atFloorStart; m_roomStartAdjusted = false;
    m_roomLayer = layer; m_roomIdx = idx; m_roomStartMs = atMs; m_roomClearedMs = 0;
    m_roomInfo = info;
    TrackerEvent e = Ev(TrackerEvent::Type::RoomEntered, atMs);
    e.layer = layer; e.roomIdx = idx; e.info = info; e.isBoss = isBoss;
    out.push_back(e);
}

// The boss room starts. Only bosses seen from now on count for the kill: one seen
// earlier (through the wall) may be out of the list again.
void RunTracker::OpenBossRoom(std::vector<TrackerEvent>& out, const TrackerInput& in) {
    CloseRoomIfOpen();
    const int layer = std::clamp(m_layerCount - 1, 0, 7);
    OpenRoom(out, layer, 0, in.rooms[layer], /*isBoss*/true, false, in.nowMs);
    m_bossRoomOpened = true;
    m_pending = Pending{};
    m_bosses.clear();
    m_bossLastMs = 0;
}

// The open room is done: emits RoomCleared and keeps the room as the frozen ✓ display until the
// next one starts. False when no room is open or it was cleared before.
bool RunTracker::FreezeRoom(std::vector<TrackerEvent>& out, uint64_t atMs) {
    if (!m_roomOpen || m_roomCleared) return false;
    TrackerEvent e = Ev(TrackerEvent::Type::RoomCleared, atMs);
    e.layer = m_roomLayer; e.roomIdx = m_roomIdx; e.info = m_roomInfo; e.isBoss = m_roomIsBoss;
    out.push_back(e);
    m_roomCleared = true;
    m_roomClearedMs = atMs;
    ++m_roomsCleared;
    return true;
}

// Ends the display of the open room; one that was not cleared stays un-cleared.
void RunTracker::CloseRoomIfOpen() {
    if (!m_roomOpen) return;
    m_roomOpen = false; m_roomCleared = false; m_roomIsBoss = false;
    m_roomAtFloorStart = false; m_roomStartAdjusted = false;
    m_roomClearedMs = 0;
}

void RunTracker::RelabelRoom(std::vector<TrackerEvent>& out, int layer, int idx,
                             const TrackerRoomInfo& info, uint64_t atMs) {
    m_roomLayer = layer; m_roomIdx = idx; m_roomInfo = info;
    TrackerEvent e = Ev(TrackerEvent::Type::RoomRelabeled, atMs);
    e.layer = layer; e.roomIdx = idx; e.info = info;
    out.push_back(e);
}

void RunTracker::EnterFloor(std::vector<TrackerEvent>& out, const TrackerInput& in) {
    m_floorNum = in.floorNum; m_floorName = in.floorName;
    m_floorStartMs = in.nowMs; m_layerCount = in.layerCount;
    m_roomsCleared = 0; m_bossKilledThisFloor = false; m_bossRoomOpened = false;
    m_prevChoicesMade = in.choicesMade;
    m_driftMs = 0;
    m_honourEmptyMs = 0; m_hpEmptyMs = 0;   // a new floor: the run went on
    m_floorOpen = true;
    m_pending = Pending{};
    m_bosses.clear();
    m_bossLastMs = 0;
    out.push_back(Ev(TrackerEvent::Type::FloorEntered, in.nowMs));

    // The floor's current room opens at zone arrival: on a fresh floor layer 0, its identity
    // unknown until its late commit, its start moved later by the entrance door's flip.
    int layer = (in.choicesMade > 0) ? in.choicesMade - 1 : 0;
    if (layer > 7) layer = 7;
    int idx = (in.choicesMade > 0) ? in.choices[layer] : -1;
    OpenRoom(out, layer, idx, in.rooms[layer], false, /*atFloorStart*/true, in.nowMs);
}

void RunTracker::ExitFloor(std::vector<TrackerEvent>& out, uint64_t atMs) {
    if (!m_floorOpen) return;
    CloseRoomIfOpen();
    m_pending = Pending{};
    TrackerEvent e = Ev(TrackerEvent::Type::FloorExited, atMs);
    e.roomsCleared = m_roomsCleared;
    out.push_back(e);
    m_floorOpen = false;
}

// The floor is done: `killMs` is the moment of the kill, `nowMs` the one it is known.
void RunTracker::FloorBossDied(std::vector<TrackerEvent>& out, uint64_t killMs, uint64_t nowMs) {
    if (m_roomIsBoss) FreezeRoom(out, killMs);                // boss room cleared at the kill
    m_bossKilledThisFloor = true;
    ++m_floorsDone;
    m_lastBossKillMs = killMs;
    out.push_back(Ev(TrackerEvent::Type::FloorBossKilled, killMs));
    m_ov.lockedFloorNum = m_floorNum;
    m_ov.lockedFloorDurationMs = killMs - m_floorStartMs;
    m_ov.floorLockedMs = nowMs;
}

// `endMs` is the run's end; `nowMs` the moment it was closed.
void RunTracker::EndRun(std::vector<TrackerEvent>& out, const char* status, uint64_t endMs,
                        uint64_t nowMs) {
    TrackerEvent e = Ev(TrackerEvent::Type::RunEnded, endMs);
    e.runStatus = status;
    e.floorsDone = m_floorsDone; e.lastFloor = m_floorNum;
    e.honourEnd = m_prevHonour;
    out.push_back(e);
    m_runEnded = true;
    if (e.runStatus == "completed") {
        m_ov.runComplete = true; m_ov.runEndMs = endMs; m_ov.runClosedMs = nowMs;
    }
}

// When Honour or life ran out for good (the first of the two), 0 when neither did.
uint64_t RunTracker::FailedAtMs() const {
    if (m_honourEmptyMs != 0 && m_hpEmptyMs != 0) return (std::min)(m_honourEmptyMs, m_hpEmptyMs);
    return m_honourEmptyMs != 0 ? m_honourEmptyMs : m_hpEmptyMs;
}

// The player is out of the trial: completed if the (last) floor's boss died, failed if
// Honour or life had run out, else abandoned.
void RunTracker::LeaveTrial(std::vector<TrackerEvent>& out, uint64_t nowMs) {
    if (m_runEnded) {
        ExitFloor(out, nowMs);
    } else if (m_bossKilledThisFloor) {
        ExitFloor(out, nowMs);
        EndRun(out, "completed", m_lastBossKillMs, nowMs);
    } else if (const uint64_t failedMs = FailedAtMs()) {
        ExitFloor(out, failedMs);
        EndRun(out, "failed", failedMs, nowMs);
    } else {
        ExitFloor(out, nowMs);
        EndRun(out, "abandoned", nowMs, nowMs);
    }
    ResetToIdle();
}

void RunTracker::Finish(uint64_t nowMs, std::vector<TrackerEvent>& out) {
    if (!m_inTrial) return;
    LeaveTrial(out, nowMs);
    UpdateOverlay();
}

void RunTracker::ResetToIdle() {
    m_inTrial = false; m_runEnded = false; m_floorOpen = false;
    m_roomOpen = false; m_roomCleared = false; m_roomIsBoss = false;
    m_roomAtFloorStart = false; m_roomStartAdjusted = false;
    m_roomLayer = -1; m_roomIdx = -1; m_roomClearedMs = 0;
    m_pending = Pending{};
    m_driftMs = 0;
    m_doorOpen.clear(); m_bosses.clear();
    m_prevHonour = -1; m_prevHp = -1;
    m_honourEmptyMs = 0; m_hpEmptyMs = 0;
    m_ov.inTrial = false; m_ov.roomOpen = false;   // the run-complete fields stay for the overlay's linger
}

void RunTracker::UpdateOverlay() {
    m_ov.inTrial = m_inTrial;
    m_ov.runStartMs = m_runStartMs;
    m_ov.floorStartMs = m_floorStartMs;
    m_ov.roomStartMs = m_roomStartMs;
    m_ov.floorNum = m_floorNum; m_ov.floorName = m_floorName;
    m_ov.roomOpen = m_roomOpen; m_ov.roomIsBoss = m_roomIsBoss;
    m_ov.roomLayer = m_roomOpen ? m_roomLayer : -1;
    m_ov.roomFrozen = m_roomOpen && m_roomCleared;
    m_ov.roomFrozenDurationMs =
        (m_ov.roomFrozen && m_roomClearedMs >= m_roomStartMs) ? m_roomClearedMs - m_roomStartMs : 0;
    m_ov.roomLabel = m_roomIsBoss ? "Boss"
                   : (!m_roomInfo.type.empty() ? m_roomInfo.type
                                               : (m_roomOpen ? std::string("?") : std::string()));
}

// Takes the graph as it reads now for this floor's. The open room moves to the layer it
// names, unless a door click opened it ahead of its commit.
void RunTracker::AdoptGraph(std::vector<TrackerEvent>& out, const TrackerInput& in) {
    const bool counterWasHigh = in.choicesMade < m_prevChoicesMade;
    m_layerCount = in.layerCount;
    m_prevChoicesMade = in.choicesMade;
    m_pending = Pending{};                                    // committed by the graph that was wrong
    if (!m_roomOpen || m_roomIsBoss) return;

    const int committed = (in.choicesMade > 0) ? (std::min)(in.choicesMade - 1, 7) : 0;
    const bool aheadOfCommit = m_roomIdx < 0 && m_roomLayer == in.choicesMade;
    if (!aheadOfCommit) {
        const int idx = (in.choicesMade > 0) ? in.choices[committed] : -1;
        if (m_roomLayer != committed || m_roomIdx != idx)
            RelabelRoom(out, committed, idx, in.rooms[committed], in.nowMs);
    }
    // A counter that read too high also "cleared" the room the player is still in.
    if (counterWasHigh && m_roomCleared && m_roomClearedMs == m_commitFreezeMs) {
        m_roomCleared = false; m_roomClearedMs = 0;
        --m_roomsCleared;
    }
}

// True while the graph read of this tick is not to be used: it has another layer count
// than the floor's, or fewer choices than were made. The same reading held for
// kGraphDriftMs is adopted, so one bad read cannot silence the rest of the floor.
bool RunTracker::GraphDrifted(std::vector<TrackerEvent>& out, const TrackerInput& in) {
    if (in.layerCount == m_layerCount && in.choicesMade >= m_prevChoicesMade) {
        m_driftMs = 0;
        return false;
    }
    if (m_driftMs == 0 || in.layerCount != m_driftLayers || in.choicesMade != m_driftChoices) {
        m_driftMs = in.nowMs; m_driftLayers = in.layerCount; m_driftChoices = in.choicesMade;
        return true;
    }
    if (in.nowMs - m_driftMs < kGraphDriftMs) return true;
    m_driftMs = 0;
    AdoptGraph(out, in);
    return false;
}

// Remembers since when a vital that was above 0 reads 0; above 0 again it is no longer
// empty (a boon can defy death). -1 (unknown) changes nothing.
static void NoteVital(int value, uint64_t nowMs, int& prev, uint64_t& emptyMs) {
    if (value < 0) return;
    if (value > 0) emptyMs = 0;
    else if (prev > 0) emptyMs = nowMs;
    prev = value;
}

void RunTracker::Tick(const TrackerInput& in, std::vector<TrackerEvent>& out) {
    if (!in.inGame) return;

    // Entity ids are per area instance: the door and boss sensors start anew.
    if (!m_areaCounterInit) {
        m_areaCounterInit = true;
        m_lastAreaCounter = in.areaChangeCounter;
    } else if (in.areaChangeCounter != m_lastAreaCounter) {
        m_lastAreaCounter = in.areaChangeCounter;
        m_doorOpen.clear();
        m_bosses.clear();
    }

    // A selector door going from closed to open; a first sighting is never a flip. The other door
    // kinds say nothing here: the device's commit is the room-cleared signal.
    bool selectorFlipped = false;
    for (const auto& d : in.doors) {
        auto it = m_doorOpen.find(d.id);
        bool prev = (it != m_doorOpen.end()) ? it->second : d.open;
        if (!prev && d.open && d.kind == DoorKind::Selector)
            selectorFlipped = true;
        m_doorOpen[d.id] = d.open;
    }
    if (selectorFlipped) m_lastSelectorFlipMs = in.nowMs;

    // The map device stands only at a room's end and in the floor's foyer, so the panel opening
    // while a room is engaged means the player is at that room's end.
    const bool panelOpened = in.panelVisible && !m_prevPanelVisible;
    m_prevPanelVisible = in.panelVisible;

    NoteVital(in.honour, in.nowMs, m_prevHonour, m_honourEmptyMs);
    NoteVital(in.playerHp, in.nowMs, m_prevHp, m_hpEmptyMs);

    if (!m_inTrial) {
        if (in.floorValid && in.floorNum > 0) {
            m_inTrial = true; m_runEnded = false;
            m_runStartMs = in.nowMs; m_floorsDone = 0; m_lastBossKillMs = 0;
            m_ov = Overlay{};
            m_floorNum = in.floorNum; m_floorName = in.floorName;   // for Ev() on RunStarted
            TrackerEvent e = Ev(TrackerEvent::Type::RunStarted, in.nowMs);
            e.charName = in.charName; e.areaLevel = in.areaLevel;
            out.push_back(e);
            EnterFloor(out, in);
        }
        UpdateOverlay();
        return;
    }

    if (in.trialAbsent) {
        LeaveTrial(out, in.nowMs);
        UpdateOverlay();
        return;
    }

    if (m_runEnded) { UpdateOverlay(); return; }         // floor 4 done: only the exit is left
    if (!in.floorValid) { UpdateOverlay(); return; }     // loading between floors

    if (in.floorNum > 0 && in.floorNum != m_floorNum) {
        // The door to the next floor opens only after the boss died, seen or not.
        if (in.floorNum > m_floorNum && !m_bossKilledThisFloor) {
            FloorBossDied(out, m_bossLastMs != 0 ? m_bossLastMs : in.nowMs, in.nowMs);
        }
        ExitFloor(out, in.nowMs);
        EnterFloor(out, in);
        UpdateOverlay();
        return;
    }

    if (GraphDrifted(out, in)) { UpdateOverlay(); return; }

    bool flipConsumed = false;

    // 0) The map panel opening while a room is engaged clears it. Layer 0 needs its own commit
    //    first: opening the map in the foyer must not freeze the floor's first room.
    if (panelOpened && m_roomOpen && !m_roomCleared && !m_roomIsBoss &&
        (m_roomLayer > 0 || in.choicesMade >= 1)) {
        FreezeRoom(out, in.nowMs);
    }

    // 1) Choice commits.
    //    - The open room's OWN layer: its late identity (relabel).
    //    - A HIGHER layer: the player is at the junction and the open room is done. With a
    //      selector flip it was the door click and the new room starts at once; without one it
    //      is PENDING until the click.
    if (in.choicesMade > m_prevChoicesMade) {
        for (int L = m_prevChoicesMade; L < in.choicesMade && L < 8; ++L) {
            int idx = in.choices[L];
            if (m_roomOpen && L == m_roomLayer) {
                if (m_roomIdx < 0 && idx >= 0)
                    RelabelRoom(out, L, idx, in.rooms[L], in.nowMs);
            } else if (L > m_roomLayer || !m_roomOpen) {
                if (FreezeRoom(out, in.nowMs))                // device / click junction moment
                    m_commitFreezeMs = in.nowMs;
                // A click's door flip and its commit can land a tick apart: a flip in the last
                // second means this commit is the click.
                const bool clickCommit = selectorFlipped ||
                    (m_lastSelectorFlipMs > 0 && in.nowMs >= m_lastSelectorFlipMs &&
                     in.nowMs - m_lastSelectorFlipMs <= 1000);
                if (clickCommit) {
                    CloseRoomIfOpen();
                    OpenRoom(out, L, idx, in.rooms[L], false, false, in.nowMs);
                    m_pending = Pending{};
                    flipConsumed = true;
                } else {
                    m_pending.active = true;
                    m_pending.layer = L; m_pending.idx = idx; m_pending.info = in.rooms[L];
                }
            }
        }
        m_prevChoicesMade = in.choicesMade;
    } else if (m_roomOpen && !m_roomIsBoss && m_roomLayer >= 0 && m_roomLayer < in.choicesMade) {
        // The committed value was rewritten without a count change: the map's pre-selection,
        // overwritten by the click on another door.
        int cur = in.choices[m_roomLayer];
        if (cur >= 0 && cur != m_roomIdx)
            RelabelRoom(out, m_roomLayer, cur, in.rooms[m_roomLayer], in.nowMs);
    }
    if (m_roomOpen && m_roomInfo.type.empty() && m_roomLayer >= 0 && m_roomLayer < 8 &&
        !in.rooms[m_roomLayer].type.empty()) {
        // The contents were read late: the label is refreshed without an event.
        m_roomInfo = in.rooms[m_roomLayer];
    }
    if (m_pending.active && m_pending.layer < in.choicesMade) {
        // The same rewrite, before the pending room starts.
        int cur = in.choices[m_pending.layer];
        if (cur >= 0 && cur != m_pending.idx) {
            m_pending.idx = cur; m_pending.info = in.rooms[m_pending.layer];
        }
    }

    // 2) A selector flip no commit of this tick consumed is, in this order:
    //    a. the click on the pending room's door;
    //    b. with the open room cleared, the choice itself: the next layer starts, its identity
    //       possibly unknown until the commit, which can come much later (above all at the
    //       first junction); after the last normal layer it is the boss door;
    //    c. in the floor's first room the entrance click: the room's start moves there, so the
    //       time in the foyer does not count for it;
    //    d. with every normal layer committed, the boss door.
    if (selectorFlipped && !flipConsumed) {
        if (m_pending.active) {
            CloseRoomIfOpen();                             // frozen ✓ room ends here
            OpenRoom(out, m_pending.layer, m_pending.idx, m_pending.info, false, false, in.nowMs);
            m_pending = Pending{};
        } else if (m_roomOpen && m_roomCleared && !m_roomIsBoss &&
                   m_roomLayer + 1 < in.layerCount) {
            const int L = (std::min)(m_roomLayer + 1, 7);
            if (L == in.layerCount - 1) {
                OpenBossRoom(out, in);
            } else {
                CloseRoomIfOpen();
                OpenRoom(out, L, (L < in.choicesMade) ? in.choices[L] : -1, in.rooms[L],
                         false, false, in.nowMs);
            }
        } else if (m_roomOpen && !m_roomCleared && m_roomAtFloorStart && m_roomLayer == 0 &&
                   !m_roomStartAdjusted && in.nowMs > m_roomStartMs) {
            m_roomStartMs = in.nowMs;
            m_roomStartAdjusted = true;
            TrackerEvent e = Ev(TrackerEvent::Type::RoomStartAdjusted, in.nowMs);
            e.layer = m_roomLayer; e.roomIdx = m_roomIdx; e.info = m_roomInfo;
            out.push_back(e);
        } else if (!m_bossRoomOpened &&
                   m_layerCount > 1 && m_prevChoicesMade >= m_layerCount - 1) {
            // No commit of a higher layer ever clears the last normal room, so the flip does.
            FreezeRoom(out, in.nowMs);
            OpenBossRoom(out, in);
        }
    }

    // 3) Boss sighting fallback: a boss is visible through the wall from the last
    //    room, so a sighting opens the boss room only once that room (the last
    //    normal layer) is frozen. A boss already dead forces the switch so the
    //    death machinery can run even if the boss-door flip was missed.
    if (!m_bossRoomOpened && !in.bosses.empty()) {
        const bool anyBossDead = std::any_of(in.bosses.begin(), in.bosses.end(),
                                             [](const BossState& b) { return !b.alive; });
        const bool lastRoomDone = m_roomCleared && m_roomLayer >= (std::min)(m_layerCount, 8) - 2;
        if (!m_roomOpen || lastRoomDone || anyBossDead) {
            FreezeRoom(out, in.nowMs);   // only reachable un-frozen in the forced case
            OpenBossRoom(out, in);
        }
    }

    // 4) Boss tracking + death: every boss seen in the boss room is dead by hp, or gone
    //    for kBossAbsenceMs with the player near its last place. The kill is stamped
    //    with the moment of the last death or sighting, not of this decision.
    if (m_bossRoomOpened && !m_bossKilledThisFloor) {
        for (const auto& b : in.bosses) {
            BossTrack& t = m_bosses[b.id];
            if (b.alive) t.deadMs = 0;
            else if (t.deadMs == 0) t.deadMs = in.nowMs;
            t.seenMs = in.nowMs; t.goneMs = 0;
            t.x = b.gridX; t.y = b.gridY;
        }
        const uint64_t tickMs = (std::min)(in.nowMs - m_bossTickMs, kMaxTickMs);
        m_bossTickMs = in.nowMs;
        bool allDead = !m_bosses.empty();
        for (auto& [id, t] : m_bosses) {
            m_bossLastMs = (std::max)(m_bossLastMs, t.deadMs != 0 ? t.deadMs : t.seenMs);
            if (t.deadMs != 0) continue;
            const float dx = in.playerX - t.x, dy = in.playerY - t.y;
            const bool inReach = dx * dx + dy * dy <= kBossAbsenceRange * kBossAbsenceRange;
            if (inReach && t.seenMs != in.nowMs) t.goneMs += tickMs;
            if (t.goneMs <= kBossAbsenceMs) allDead = false;
        }
        if (allDead) {
            FloorBossDied(out, m_bossLastMs, in.nowMs);
            if (m_floorNum == 4)
                EndRun(out, "completed", m_bossLastMs, in.nowMs);
        }
    }

    UpdateOverlay();
}

} // namespace sekhema
