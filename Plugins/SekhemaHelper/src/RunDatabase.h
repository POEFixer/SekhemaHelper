#pragma once
// RunDatabase.h — the run history (runs, floors, rooms) in SQLite, whose amalgamation
// (lib/sqlite3.c) is compiled into the DLL. SDK-free. Every method does nothing when the database
// did not open.
#include "RunTracker.h"   // TrackerRoomInfo
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

struct sqlite3;

namespace sekhema {

class RunDatabase {
public:
    bool Open(const std::filesystem::path& pluginDir);   // <dir>/data/sekhema_runs.db, creates schema
    void Close();
    // Runs and floors a crash left open: closed from what was stored of them. Only while no run
    // is being recorded.
    void CloseDanglingRuns();

    // The writes made while a Batch lives are one commit.
    class Batch {
    public:
        explicit Batch(RunDatabase& db);
        ~Batch();
        Batch(const Batch&) = delete;
        Batch& operator=(const Batch&) = delete;
    private:
        RunDatabase& m_owner;
        bool m_open = false;
    };

    // Begin*: the new row's id, -1 when it was not stored. The other writes take such an id
    // and do nothing.
    int64_t BeginRun(const std::string& charName, int areaLevel, uint64_t startedMs);
    void    EndRun(int64_t runId, uint64_t endedMs, const std::string& status,
                   int floorsDone, int lastFloor, int honourEnd);
    int64_t BeginFloor(int64_t runId, int floorNum, const std::string& floorName, uint64_t enteredMs);
    void    SetFloorBossKilled(int64_t floorId, uint64_t killedMs);
    void    EndFloor(int64_t floorId, uint64_t exitedMs, int roomsCleared);
    int64_t BeginRoom(int64_t floorId, int layer, int roomIdx, const TrackerRoomInfo& info,
                      uint64_t enteredMs, bool isBoss);
    void    RelabelRoom(int64_t roomId, int layer, int roomIdx, const TrackerRoomInfo& info);
    void    UpdateRoomStart(int64_t roomId, uint64_t enteredMs);
    void    EndRoom(int64_t roomId, uint64_t clearedMs);

    struct RunRow   { int64_t id = 0; std::string charName; int areaLevel = 0;
                      int64_t durationMs = -1; std::string status; int floorsDone = 0, lastFloor = 0;
                      std::string startedText; };
    struct FloorRow { int64_t id = 0; int floorNum = 0; std::string floorName;
                      int64_t durationMs = -1; int64_t bossKilledMs = -1; int roomsCleared = 0; };
    struct RoomRow  { int layer = 0; std::string type, affliction, reward;
                      int64_t durationMs = -1; bool isBoss = false; };
    struct Stats    { int total = 0, completed = 0; int64_t bestMs = -1, avgMs = -1; };

    std::vector<RunRow>   QueryRuns(int limit = 200);    // newest first
    std::vector<FloorRow> QueryFloors(int64_t runId);    // by entered time
    std::vector<RoomRow>  QueryRooms(int64_t floorId);   // by entered time
    Stats  QueryStats();                                 // best/avg over completed runs
    void   DeleteRun(int64_t runId);                     // removes floors + rooms too
    void   ClearAll(int64_t keepRunId = -1);             // every run but this one

private:
    sqlite3* m_db = nullptr;
    bool Exec(const char* sql);
    bool CreateTables();
};

} // namespace sekhema
