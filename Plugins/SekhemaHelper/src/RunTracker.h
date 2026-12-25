#pragma once
// RunTracker.h — the run / floor / room timing state machine. SDK-free: one TrackerInput per
// worker snapshot in, TrackerEvents out (SekhemaHelper.cpp stores them in the RunDatabase; the
// timer window reads GetOverlay()).
//
// The model, measured on the live game (spec 2026-07-02, v2 room flow):
//  - A layer beyond the open room commits without a selector-door flip: the player used the
//    Trial Map device at the room's end. The open room is CLEARED there (its timer freezes,
//    shown with a check mark) and the next one is PENDING; the door click (the flip) STARTS it.
//    With a flip in the same tick or up to a second before, the commit is the click itself:
//    clear and start together.
//  - The open room's OWN layer commits: its identity only (the floor's first room commits
//    late). The boss layer never commits.
//  - The boss room starts on the boss door's flip, or on a boss sighting once the last normal
//    room is frozen. It ends with the boss: hp 0, a long absence while the player is near its
//    last place, or the next floor reached. The graph never records the kill.
//  - Honour or life running out does not end the run: leaving the trial does, and the run is
//    then stored as failed at the moment the vital ran out.
//  - A floor is one zone, foyer included: floor boundaries are zone changes.
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace sekhema {

struct TrackerRoomInfo { std::string type, affliction, reward; };

enum class DoorKind { Selector, Completion, Transition };
struct DoorState { uint32_t id = 0; DoorKind kind = DoorKind::Selector; bool open = false; };
struct BossState { uint32_t id = 0; bool alive = false; float gridX = 0, gridY = 0; };

struct TrackerInput {
    uint64_t nowMs = 0;
    bool     inGame = false;
    uint64_t areaChangeCounter = 0;
    bool     floorValid = false;    // trial panel resolved this tick
    bool     trialAbsent = false;   // in game AND outside the trial
    int      floorNum = 0;          // 1..4 (the zone id, else the tileset), 0 unknown
    std::string floorName;          // tileset string ("Caverns"...)
    int      layerCount = 0;
    int      choicesMade = 0;       // Counter & 7
    std::array<int, 8> choices{ {-1,-1,-1,-1,-1,-1,-1,-1} };
    std::array<TrackerRoomInfo, 8> rooms{};   // graph info per layer (chosen idx); [layerCount-1] = boss node
    int      honour = -1;           // -1 unknown
    int      playerHp = -1;         // -1 unknown
    float    playerX = 0, playerY = 0;   // player's grid position
    bool     panelVisible = false;  // the Trial-Map panel is open on screen
    std::vector<DoorState> doors;   // absolute open-state of nearby trial doors this tick
    std::vector<BossState> bosses;  // current-floor boss entities visible this tick
    std::string charName;
    int      areaLevel = 0;
};

struct TrackerEvent {
    enum class Type { RunStarted, FloorEntered, RoomEntered, RoomRelabeled, RoomStartAdjusted,
                      RoomCleared, FloorBossKilled, FloorExited, RunEnded };
    Type type{};
    uint64_t atMs = 0;
    int  floorNum = 0; std::string floorName;
    int  layer = -1, roomIdx = -1;
    TrackerRoomInfo info; bool isBoss = false;
    int  roomsCleared = 0;                                 // FloorExited
    std::string runStatus;                                 // RunEnded: completed|failed|abandoned
    int  honourEnd = -1, floorsDone = 0, lastFloor = 0;    // RunEnded
    std::string charName; int areaLevel = 0;               // RunStarted
};

class RunTracker {
public:
    void Tick(const TrackerInput& in, std::vector<TrackerEvent>& out);

    // Ends the open run as leaving the trial does (the plugin is being turned off);
    // no events without a run.
    void Finish(uint64_t nowMs, std::vector<TrackerEvent>& out);

    bool InTrial() const { return m_inTrial; }

    struct Overlay {
        bool inTrial = false;
        uint64_t runStartMs = 0, floorStartMs = 0, roomStartMs = 0;
        int floorNum = 0; std::string floorName;
        std::string roomLabel; bool roomOpen = false; bool roomIsBoss = false;
        int roomLayer = -1;                      // 0-based graph layer of the open room
        bool roomFrozen = false;                 // cleared at the device, next not started yet
        uint64_t roomFrozenDurationMs = 0;       // frozen (final) room duration for the ✓ display
        uint64_t floorLockedMs = 0;              // when the floor's end was seen (starts the lock display)
        int lockedFloorNum = 0; uint64_t lockedFloorDurationMs = 0;
        bool runComplete = false;
        uint64_t runEndMs = 0;                   // the final boss kill: the end of the shown duration
        uint64_t runClosedMs = 0;                // when the run was closed (starts the linger)
    };
    const Overlay& GetOverlay() const { return m_ov; }

private:
    TrackerEvent Ev(TrackerEvent::Type t, uint64_t atMs) const;
    void OpenRoom(std::vector<TrackerEvent>& out, int layer, int idx, const TrackerRoomInfo& info,
                  bool isBoss, bool atFloorStart, uint64_t atMs);
    void OpenBossRoom(std::vector<TrackerEvent>& out, const TrackerInput& in);
    bool FreezeRoom(std::vector<TrackerEvent>& out, uint64_t atMs);
    void CloseRoomIfOpen();
    void RelabelRoom(std::vector<TrackerEvent>& out, int layer, int idx, const TrackerRoomInfo& info, uint64_t atMs);
    void EnterFloor(std::vector<TrackerEvent>& out, const TrackerInput& in);
    void ExitFloor(std::vector<TrackerEvent>& out, uint64_t atMs);
    void FloorBossDied(std::vector<TrackerEvent>& out, uint64_t killMs, uint64_t nowMs);
    void EndRun(std::vector<TrackerEvent>& out, const char* status, uint64_t endMs, uint64_t nowMs);
    void LeaveTrial(std::vector<TrackerEvent>& out, uint64_t nowMs);
    bool GraphDrifted(std::vector<TrackerEvent>& out, const TrackerInput& in);
    void AdoptGraph(std::vector<TrackerEvent>& out, const TrackerInput& in);
    uint64_t FailedAtMs() const;
    void ResetToIdle();
    void UpdateOverlay();

    // run state
    bool m_inTrial = false;
    bool m_runEnded = false;        // completed (floor 4) emitted; waiting for trial exit
    bool m_floorOpen = false;       // FloorEntered emitted, FloorExited pending
    uint64_t m_runStartMs = 0;
    int m_floorsDone = 0;
    uint64_t m_lastBossKillMs = 0;
    // floor state
    int m_floorNum = 0; std::string m_floorName;
    uint64_t m_floorStartMs = 0;
    int m_layerCount = 0;
    int m_roomsCleared = 0;
    bool m_bossKilledThisFloor = false;
    bool m_bossRoomOpened = false;
    int m_prevChoicesMade = 0;
    // a graph read that disagrees with this floor's (layer count, or fewer choices)
    // and since when it has read the same
    uint64_t m_driftMs = 0; int m_driftLayers = 0, m_driftChoices = 0;
    // room state (a cleared room stays "open" as the frozen ✓ display until
    // the next room starts)
    bool m_roomOpen = false, m_roomCleared = false, m_roomIsBoss = false;
    bool m_roomAtFloorStart = false, m_roomStartAdjusted = false;
    int m_roomLayer = -1, m_roomIdx = -1;
    uint64_t m_roomStartMs = 0, m_roomClearedMs = 0;
    uint64_t m_commitFreezeMs = 0;                               // last freeze by a choice commit
    TrackerRoomInfo m_roomInfo;
    // committed at the device, no door click yet
    struct Pending { bool active = false; int layer = -1, idx = -1; TrackerRoomInfo info; };
    Pending m_pending;
    // sensors
    uint64_t m_lastAreaCounter = 0; bool m_areaCounterInit = false;
    bool m_prevPanelVisible = false;
    uint64_t m_lastSelectorFlipMs = 0;                           // click->commit race window
    std::unordered_map<uint32_t, bool> m_doorOpen;               // last seen open state
    struct BossTrack {
        uint64_t deadMs = 0;                                     // first seen at hp 0; 0 = alive
        uint64_t seenMs = 0;                                     // last seen
        uint64_t goneMs = 0;                                     // time out of the list with the player near
        float x = 0, y = 0;                                      // last place
    };
    std::unordered_map<uint32_t, BossTrack> m_bosses;            // seen since the boss room opened
    uint64_t m_bossTickMs = 0;                                   // the tick before, for goneMs
    uint64_t m_bossLastMs = 0;                                   // last death or sighting of any of them
    // Last known honour / hp and since when it is empty (0 = it is not).
    int m_prevHonour = -1, m_prevHp = -1;
    uint64_t m_honourEmptyMs = 0, m_hpEmptyMs = 0;

    Overlay m_ov;
};

} // namespace sekhema
