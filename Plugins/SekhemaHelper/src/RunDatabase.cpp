#include "RunDatabase.h"
#include "sqlite3.h"
#include <Windows.h>

namespace sekhema {

namespace {
// A statement that could not be prepared (or no database) binds nothing and yields no rows.
class Stmt {
public:
    Stmt(sqlite3* db, const char* sql) {
        if (db && sqlite3_prepare_v2(db, sql, -1, &m_st, nullptr) != SQLITE_OK)
            m_st = nullptr;
    }
    ~Stmt() { if (m_st) sqlite3_finalize(m_st); }
    Stmt(const Stmt&) = delete; Stmt& operator=(const Stmt&) = delete;

    void BindI64(int i, int64_t v)            { if (m_st) sqlite3_bind_int64(m_st, i, v); }
    void BindInt(int i, int v)                { if (m_st) sqlite3_bind_int(m_st, i, v); }
    void BindText(int i, const std::string& s){ if (m_st) sqlite3_bind_text(m_st, i, s.c_str(), -1, SQLITE_TRANSIENT); }
    bool Step()                               { return m_st && sqlite3_step(m_st) == SQLITE_ROW; }
    bool Run()                                { return m_st && sqlite3_step(m_st) == SQLITE_DONE; }

    int64_t     I64(int c)  const { return sqlite3_column_int64(m_st, c); }
    int         Int(int c)  const { return sqlite3_column_int(m_st, c); }
    bool        Null(int c) const { return sqlite3_column_type(m_st, c) == SQLITE_NULL; }
    std::string Text(int c) const {
        const unsigned char* t = sqlite3_column_text(m_st, c);
        return t ? reinterpret_cast<const char*>(t) : "";
    }
private:
    sqlite3_stmt* m_st = nullptr;
};

// The id of the row `s` inserts, -1 when the insert was refused (last_insert_rowid would then
// still name an older row, of any table).
int64_t InsertedId(sqlite3* db, Stmt& s) { return s.Run() ? sqlite3_last_insert_rowid(db) : -1; }
} // namespace

bool RunDatabase::Open(const std::filesystem::path& pluginDir) {
    namespace fs = std::filesystem;
    fs::path dataDir = pluginDir / "data";
    std::error_code ec;
    if (!fs::exists(dataDir, ec)) fs::create_directories(dataDir, ec);

    fs::path dbPath = dataDir / "sekhema_runs.db";
    // sqlite3_open takes UTF-8; path::string() would give the ANSI code page.
    std::wstring wide = dbPath.wstring();
    int needed = ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                                       nullptr, 0, nullptr, nullptr);
    std::string utf8(static_cast<size_t>(needed), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()),
                          utf8.data(), needed, nullptr, nullptr);

    if (sqlite3_open(utf8.c_str(), &m_db) != SQLITE_OK) {
        if (m_db) { sqlite3_close(m_db); m_db = nullptr; }
        return false;
    }
    Exec("PRAGMA foreign_keys = ON;");
    // Write-ahead log with synchronous=NORMAL: a commit appends to the log instead of flushing
    // a rollback journal and the database (the run events are written on the render thread).
    // Where the log is refused (a file system without shared memory) the defaults stay.
    bool wal = false;
    { Stmt journal(m_db, "PRAGMA journal_mode = WAL;"); wal = journal.Step() && journal.Text(0) == "wal"; }
    if (wal) Exec("PRAGMA synchronous = NORMAL;");
    if (!CreateTables()) { Close(); return false; }
    return true;
}

void RunDatabase::Close() {
    if (m_db) { sqlite3_close(m_db); m_db = nullptr; }
}

bool RunDatabase::Exec(const char* sql) {
    return m_db && sqlite3_exec(m_db, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
}

RunDatabase::Batch::Batch(RunDatabase& db) : m_owner(db), m_open(db.Exec("BEGIN IMMEDIATE;")) {}

RunDatabase::Batch::~Batch() {
    // A refused commit (disk full) keeps the transaction open: end it, or every later write
    // would wait inside it.
    if (m_open && !m_owner.Exec("COMMIT;")) m_owner.Exec("ROLLBACK;");
}

bool RunDatabase::CreateTables() {
    return Exec(R"(
        CREATE TABLE IF NOT EXISTS runs (
          id INTEGER PRIMARY KEY AUTOINCREMENT,
          char_name TEXT DEFAULT '', area_level INTEGER DEFAULT 0,
          started_at_ms INTEGER NOT NULL, started_at TEXT NOT NULL,
          ended_at_ms INTEGER, duration_ms INTEGER,
          status TEXT NOT NULL DEFAULT 'in_progress',
          floors_done INTEGER DEFAULT 0, last_floor INTEGER DEFAULT 0,
          honour_end INTEGER DEFAULT -1);
        CREATE TABLE IF NOT EXISTS floors (
          id INTEGER PRIMARY KEY AUTOINCREMENT,
          run_id INTEGER NOT NULL REFERENCES runs(id) ON DELETE CASCADE,
          floor_num INTEGER, floor_name TEXT,
          entered_at_ms INTEGER NOT NULL, boss_killed_at_ms INTEGER, exited_at_ms INTEGER,
          duration_ms INTEGER, rooms_cleared INTEGER DEFAULT 0);
        CREATE TABLE IF NOT EXISTS rooms (
          id INTEGER PRIMARY KEY AUTOINCREMENT,
          floor_id INTEGER NOT NULL REFERENCES floors(id) ON DELETE CASCADE,
          layer INTEGER, room_idx INTEGER, room_type TEXT, affliction TEXT, reward TEXT,
          entered_at_ms INTEGER NOT NULL, cleared_at_ms INTEGER, duration_ms INTEGER,
          is_boss INTEGER DEFAULT 0);
        CREATE INDEX IF NOT EXISTS idx_runs_started ON runs(started_at_ms DESC);
        CREATE INDEX IF NOT EXISTS idx_floors_run ON floors(run_id);
        CREATE INDEX IF NOT EXISTS idx_rooms_floor ON rooms(floor_id);
    )");
}

void RunDatabase::CloseDanglingRuns() {
    // As leaving the trial at the last stored moment would have closed them. Floors first, of
    // every run: the last floor of a completed run is still open, because the run ends at that
    // floor's boss kill and the floor only when the player leaves the trial. A run in progress
    // is completed when the last floor's boss died, else abandoned.
    Batch batch(*this);
    Exec(R"(
        UPDATE floors SET
          duration_ms = boss_killed_at_ms - entered_at_ms,
          rooms_cleared = (SELECT COUNT(*) FROM rooms
                           WHERE floor_id = floors.id AND cleared_at_ms IS NOT NULL)
        WHERE exited_at_ms IS NULL;
        UPDATE runs SET
          floors_done = (SELECT COUNT(*) FROM floors
                         WHERE run_id = runs.id AND boss_killed_at_ms IS NOT NULL),
          last_floor = COALESCE((SELECT MAX(floor_num) FROM floors WHERE run_id = runs.id), 0),
          ended_at_ms = COALESCE(
            (SELECT boss_killed_at_ms FROM floors WHERE run_id = runs.id ORDER BY id DESC LIMIT 1),
            (SELECT MAX(at_ms) FROM (
               SELECT run_id, entered_at_ms AS at_ms FROM floors
               UNION ALL SELECT run_id, exited_at_ms FROM floors
               UNION ALL SELECT f.run_id, r.entered_at_ms FROM rooms r JOIN floors f ON f.id = r.floor_id
               UNION ALL SELECT f.run_id, r.cleared_at_ms FROM rooms r JOIN floors f ON f.id = r.floor_id)
             WHERE run_id = runs.id))
        WHERE status = 'in_progress';
        UPDATE runs SET
          duration_ms = NULLIF(ended_at_ms - started_at_ms, 0),
          status = CASE WHEN (SELECT boss_killed_at_ms FROM floors
                              WHERE run_id = runs.id ORDER BY id DESC LIMIT 1) IS NOT NULL
                        THEN 'completed' ELSE 'abandoned' END
        WHERE status = 'in_progress';
    )");
}

int64_t RunDatabase::BeginRun(const std::string& charName, int areaLevel, uint64_t startedMs) {
    if (!m_db) return -1;
    Stmt s(m_db, "INSERT INTO runs (char_name, area_level, started_at_ms, started_at) "
                 "VALUES (?1, ?2, ?3, datetime(?3/1000,'unixepoch','localtime'));");
    s.BindText(1, charName); s.BindInt(2, areaLevel); s.BindI64(3, static_cast<int64_t>(startedMs));
    return InsertedId(m_db, s);
}

void RunDatabase::EndRun(int64_t runId, uint64_t endedMs, const std::string& status,
                         int floorsDone, int lastFloor, int honourEnd) {
    if (runId < 0) return;
    Stmt s(m_db, "UPDATE runs SET ended_at_ms=?2, duration_ms=?2-started_at_ms, status=?3, "
                 "floors_done=?4, last_floor=?5, honour_end=?6 WHERE id=?1;");
    s.BindI64(1, runId); s.BindI64(2, static_cast<int64_t>(endedMs)); s.BindText(3, status);
    s.BindInt(4, floorsDone); s.BindInt(5, lastFloor); s.BindInt(6, honourEnd);
    s.Run();
}

int64_t RunDatabase::BeginFloor(int64_t runId, int floorNum, const std::string& floorName,
                                uint64_t enteredMs) {
    if (!m_db || runId < 0) return -1;
    Stmt s(m_db, "INSERT INTO floors (run_id, floor_num, floor_name, entered_at_ms) "
                 "VALUES (?1, ?2, ?3, ?4);");
    s.BindI64(1, runId); s.BindInt(2, floorNum); s.BindText(3, floorName);
    s.BindI64(4, static_cast<int64_t>(enteredMs));
    return InsertedId(m_db, s);
}

void RunDatabase::SetFloorBossKilled(int64_t floorId, uint64_t killedMs) {
    if (floorId < 0) return;
    Stmt s(m_db, "UPDATE floors SET boss_killed_at_ms=?2 WHERE id=?1;");
    s.BindI64(1, floorId); s.BindI64(2, static_cast<int64_t>(killedMs));
    s.Run();
}

void RunDatabase::EndFloor(int64_t floorId, uint64_t exitedMs, int roomsCleared) {
    if (floorId < 0) return;
    // A floor lasts from the zone entry to the boss kill, without a kill to the exit.
    Stmt s(m_db, "UPDATE floors SET exited_at_ms=?2, rooms_cleared=?3, "
                 "duration_ms=COALESCE(boss_killed_at_ms, ?2)-entered_at_ms WHERE id=?1;");
    s.BindI64(1, floorId); s.BindI64(2, static_cast<int64_t>(exitedMs)); s.BindInt(3, roomsCleared);
    s.Run();
}

int64_t RunDatabase::BeginRoom(int64_t floorId, int layer, int roomIdx, const TrackerRoomInfo& info,
                               uint64_t enteredMs, bool isBoss) {
    if (!m_db || floorId < 0) return -1;
    Stmt s(m_db, "INSERT INTO rooms (floor_id, layer, room_idx, room_type, affliction, reward, "
                 "entered_at_ms, is_boss) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8);");
    s.BindI64(1, floorId); s.BindInt(2, layer); s.BindInt(3, roomIdx);
    s.BindText(4, info.type); s.BindText(5, info.affliction); s.BindText(6, info.reward);
    s.BindI64(7, static_cast<int64_t>(enteredMs)); s.BindInt(8, isBoss ? 1 : 0);
    return InsertedId(m_db, s);
}

void RunDatabase::RelabelRoom(int64_t roomId, int layer, int roomIdx, const TrackerRoomInfo& info) {
    if (roomId < 0) return;
    Stmt s(m_db, "UPDATE rooms SET room_idx=?2, room_type=?3, affliction=?4, reward=?5, layer=?6 WHERE id=?1;");
    s.BindI64(1, roomId); s.BindInt(2, roomIdx);
    s.BindText(3, info.type); s.BindText(4, info.affliction); s.BindText(5, info.reward);
    s.BindInt(6, layer);
    s.Run();
}

void RunDatabase::UpdateRoomStart(int64_t roomId, uint64_t enteredMs) {
    if (roomId < 0) return;
    Stmt s(m_db, "UPDATE rooms SET entered_at_ms=?2, "
                 "duration_ms=CASE WHEN cleared_at_ms IS NULL THEN NULL ELSE cleared_at_ms-?2 END "
                 "WHERE id=?1;");
    s.BindI64(1, roomId); s.BindI64(2, static_cast<int64_t>(enteredMs));
    s.Run();
}

void RunDatabase::EndRoom(int64_t roomId, uint64_t clearedMs) {
    if (roomId < 0) return;
    Stmt s(m_db, "UPDATE rooms SET cleared_at_ms=?2, duration_ms=?2-entered_at_ms WHERE id=?1;");
    s.BindI64(1, roomId); s.BindI64(2, static_cast<int64_t>(clearedMs));
    s.Run();
}

std::vector<RunDatabase::RunRow> RunDatabase::QueryRuns(int limit) {
    std::vector<RunRow> out;
    Stmt s(m_db, "SELECT id, char_name, area_level, duration_ms, status, "
                 "floors_done, last_floor, started_at FROM runs "
                 "ORDER BY started_at_ms DESC LIMIT ?1;");
    s.BindInt(1, limit);
    while (s.Step()) {
        RunRow r;
        r.id = s.I64(0); r.charName = s.Text(1); r.areaLevel = s.Int(2);
        r.durationMs = s.Null(3) ? -1 : s.I64(3);
        r.status = s.Text(4); r.floorsDone = s.Int(5); r.lastFloor = s.Int(6);
        r.startedText = s.Text(7);
        out.push_back(std::move(r));
    }
    return out;
}

std::vector<RunDatabase::FloorRow> RunDatabase::QueryFloors(int64_t runId) {
    std::vector<FloorRow> out;
    Stmt s(m_db, "SELECT id, floor_num, floor_name, duration_ms, boss_killed_at_ms, "
                 "rooms_cleared FROM floors WHERE run_id=?1 ORDER BY entered_at_ms;");
    s.BindI64(1, runId);
    while (s.Step()) {
        FloorRow f;
        f.id = s.I64(0); f.floorNum = s.Int(1); f.floorName = s.Text(2);
        f.durationMs = s.Null(3) ? -1 : s.I64(3);
        f.bossKilledMs = s.Null(4) ? -1 : s.I64(4);
        f.roomsCleared = s.Int(5);
        out.push_back(std::move(f));
    }
    return out;
}

std::vector<RunDatabase::RoomRow> RunDatabase::QueryRooms(int64_t floorId) {
    std::vector<RoomRow> out;
    Stmt s(m_db, "SELECT layer, room_type, affliction, reward, duration_ms, is_boss "
                 "FROM rooms WHERE floor_id=?1 ORDER BY entered_at_ms;");
    s.BindI64(1, floorId);
    while (s.Step()) {
        RoomRow r;
        r.layer = s.Int(0);
        r.type = s.Text(1); r.affliction = s.Text(2); r.reward = s.Text(3);
        r.durationMs = s.Null(4) ? -1 : s.I64(4);
        r.isBoss = s.Int(5) != 0;
        out.push_back(std::move(r));
    }
    return out;
}

RunDatabase::Stats RunDatabase::QueryStats() {
    Stats st;
    Stmt s(m_db, "SELECT COUNT(*), "
                 "SUM(CASE WHEN status='completed' THEN 1 ELSE 0 END), "
                 "MIN(CASE WHEN status='completed' THEN duration_ms END), "
                 "CAST(AVG(CASE WHEN status='completed' THEN duration_ms END) AS INTEGER) "
                 "FROM runs;");
    if (s.Step()) {
        st.total = s.Int(0);
        st.completed = s.Null(1) ? 0 : s.Int(1);
        st.bestMs = s.Null(2) ? -1 : s.I64(2);
        st.avgMs  = s.Null(3) ? -1 : s.I64(3);
    }
    return st;
}

void RunDatabase::DeleteRun(int64_t runId) {
    // The children explicitly: the cascade needs the foreign_keys pragma, which can be refused.
    Batch batch(*this);
    { Stmt s(m_db, "DELETE FROM rooms WHERE floor_id IN (SELECT id FROM floors WHERE run_id=?1);");
      s.BindI64(1, runId); s.Run(); }
    { Stmt s(m_db, "DELETE FROM floors WHERE run_id=?1;"); s.BindI64(1, runId); s.Run(); }
    { Stmt s(m_db, "DELETE FROM runs WHERE id=?1;");       s.BindI64(1, runId); s.Run(); }
}

void RunDatabase::ClearAll(int64_t keepRunId) {
    Batch batch(*this);
    { Stmt s(m_db, "DELETE FROM rooms WHERE floor_id NOT IN (SELECT id FROM floors WHERE run_id=?1);");
      s.BindI64(1, keepRunId); s.Run(); }
    { Stmt s(m_db, "DELETE FROM floors WHERE run_id<>?1;"); s.BindI64(1, keepRunId); s.Run(); }
    { Stmt s(m_db, "DELETE FROM runs WHERE id<>?1;");       s.BindI64(1, keepRunId); s.Run(); }
}

} // namespace sekhema
