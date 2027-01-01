// SekhemaHelper — Trial of the Sekhemas helper (SDK v6).
//
// Threads: the heavy reads (floor graph, entity scan, room region, crystal route) run on the
// plugin's own worker about 7 times a second, which publishes a TickSnapshot; done in DrawUI
// they cost 13-18 ms at p99. DrawUI (render thread) copies the newest snapshot, runs the run
// tracker and the database on it and draws; per frame it still asks the host for the room
// widgets' rectangles and the map projection of every route point and marker. SDK calls are
// safe from both threads; ImGui, the tracker and SQLite belong to the render thread.
#include "../../../POEFixer/plugin_sdk/PluginSDK.h"
#include "lang_en.generated.h"   // the embedded English: once per DLL, after PluginSDK.h (Text.h)
#include "Settings.h"
#include "SettingsFile.h"
#include "Engine.h"
#include "RoomClassifier.h"
#include "SekhemaModel.h"
#include "ResourceReader.h"
#include "PlayerStats.h"
#include "WeightCalculator.h"
#include "DashboardUI.h"
#include "MapOverlay.h"
#include "EntityScanner.h"
#include "LargeMapMarkers.h"
#include "RunTracker.h"
#include "RunDatabase.h"
#include "TrialClock.h"
#include "TimerOverlay.h"
#include "SettingsUI.h"
#include "HotkeyEdge.h"
#include "AfflictionIcons.h"
#include "../../../POEFixer/plugin_sdk/PluginUi.h"
#include <imgui.h>
#include <Windows.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace sekhema {

// Heap-pointer sanity window (PoE2 UI elements live here; module code is 0x7FF…).
static constexpr uintptr_t kHeapLo = 0x10000000000ull;
static constexpr uintptr_t kHeapHi = 0x7FF000000000ull;
static bool LooksHeap(uintptr_t a) { return a >= kHeapLo && a < kHeapHi; }

// Epoch ms: the real time a run starts at.
static uint64_t WallMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
}

static uint64_t SteadyMs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

static std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    const int size = static_cast<int>(w.size());
    const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), size, nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, w.data(), size, out.data(), n, nullptr, nullptr);
    return out;
}

// Trial floor number (1..4) from the raw WorldArea id ("Sanctum_1", "Sanctum_2_Foyer_1"...),
// 0 for any other zone. The authoritative floor source: it is there even when the relic "The
// Burden of Leadership" hides all room content, and with it the tileset.
static int ParseFloorFromAreaId(const std::string& id) {
    size_t p = id.find("Sanctum_");
    if (p == std::string::npos) return 0;
    p += 8;  // past "Sanctum_"
    int n = 0; bool any = false;
    while (p < id.size() && id[p] >= '0' && id[p] <= '9') { n = n * 10 + (id[p] - '0'); ++p; any = true; }
    return (any && n >= 1 && n <= 4) ? n : 0;
}

// Inverse of FloorNumFromTileset: names the floor while the tileset itself is hidden.
static const char* FloorNameFromNum(int n) {
    return (n >= 1 && n <= 4) ? kFloorTilesets[n - 1] : "";
}

// What one worker pass publishes.
struct TickSnapshot {
    uint64_t seq = 0;
    bool     inGame = false;
    bool     paused = false;       // the game's pause menu is open (read in a trial only)
    uint64_t areaChangeCounter = 0;
    bool     trialAbsent = false;
    SekhemaFloor     floor;
    SekhemaResources res;
    PlayerDefenses   defenses;  // read with `floor` only
    TrialEntities    ents;      // region-filtered
    CrystalRoute     route;
    uintptr_t panel = 0;
    bool      panelVisible = false;
    int       playerHp = -1;
    int       areaLevel = 0;
    int       floorNumArea = 0;    // Trial floor from the raw zone id (relic-proof)
    std::string areaId;            // raw WorldArea id (diagnostics)
    int       pgx = 0, pgy = 0;
    std::string charName;
};

class SekhemaHelperPlugin : public PluginSDK::Plugin {
public:
    const char* GetName() const override { return "SekhemaHelper"; }
    bool        WantsOverlay() const override { return true; }

    void OnEnable(bool /*isGameAttached*/) override {
        if (ctx()->ImGuiContext)
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        switch (m_settingsFile.Load(m_settings, DirectoryPath())) {
        case SettingsFile::Result::Corrupt:
            ctx()->Log.Warn("SekhemaHelper: config/settings.json is damaged; the default settings are used. "
                            "It stays as it is until you change a setting, and is copied to "
                            "config/settings.json.corrupt before that.");
            break;
        case SettingsFile::Result::Unreadable:
            ctx()->Log.Warn("SekhemaHelper: config/settings.json cannot be opened (another program may use it); "
                            "the default settings are used until it can be read.");
            break;
        default:
            break;
        }
        if (m_db.Open(DirectoryPath()))
            m_db.CloseDanglingRuns();   // what a crash left open
        else
            ctx()->Log.Warn("SekhemaHelper: run history DB failed to open");
        m_hist.dirty = true;
        ResetWorkerState();
        StartWorker();
        ctx()->Log.Info("SekhemaHelper enabled");
    }

    void OnDisable() override {
        StopWorker();
        SaveSettings();
        EndRecording();
        m_db.Close();
        m_icons.ReleaseAll();
        ctx()->Log.Info("SekhemaHelper disabled");
    }

    void DrawSettings() override {
        // A separate menu window draws the settings in its own ImGui context.
        if (ctx()->ImGuiContext)
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));
        ForgetOtherCharacter();
        std::lock_guard<std::mutex> lk(m_settingsMutex);   // worker copies the profile
        m_icons.SetSources(ctx()->D3DDevice, DirectoryPath());
        DrawSettingsPanel(m_settings, &m_db, &m_hist, &m_icons, m_runId, m_defenses ? &*m_defenses : nullptr);
    }
    void SaveSettings() override {
        std::lock_guard<std::mutex> lk(m_settingsMutex);   // an unreadable file may be read now
        const bool saved = m_settingsFile.Save(m_settings, DirectoryPath());
        if (!saved && !m_saveFailed)
            ctx()->Log.Warn("SekhemaHelper: config/settings.json could not be written; it is tried again at the next save.");
        m_saveFailed = !saved;
    }

    void DrawUI() override {
        if (ctx()->ImGuiContext)
            ImGui::SetCurrentContext(static_cast<ImGuiContext*>(ctx()->ImGuiContext));

        // The show/hide hotkey, only while the game (or the program's menu) is in front.
        const int vk = m_settings.toggleVk;
        const bool down = vk != 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (m_hotkey.Pressed(vk, down, PluginUi::IsCapturingHotkey()) && ctx()->Game.IsForeground())
            m_settings.dashboardVisible = !m_settings.dashboardVisible;

        bool fresh = false;
        {
            std::lock_guard<std::mutex> lk(m_snapMutex);
            if (m_snap.seq != m_lastConsumedSeq) {
                m_lastConsumedSeq = m_snap.seq;
                m_view = m_snap;
                fresh = true;
            }
        }
        // The timers hold while the game is paused. With a controller the pause menu is a game
        // state of its own (not in game); with mouse and keyboard it is a panel over the running
        // game, which only the worker's snapshot tells.
        const bool paused = !ctx()->Game.IsInGame() || (m_view.inGame && m_view.paused);
        m_clock.Tick(SteadyMs(), paused);
        // Until a run starts the clock is the real time, so the run is stored with its real date.
        if (fresh && !m_tracker.InTrial() && m_view.floor.structurePresent) m_clock.Restart(WallMs());
        const uint64_t nowMs = m_clock.Now();

        if (fresh) {
            m_floor = m_view.floor;
            m_res   = m_view.res;
            m_ents  = m_view.ents;
            m_route = m_view.route;
            m_panel = m_view.panel;
            if (m_floor.structurePresent) {
                m_defenses = m_view.defenses;
                if (!m_view.charName.empty()) m_defensesOf = m_view.charName;
            }
            TickRunTracker(m_view, nowMs);
        }

        if (m_floor.structurePresent) {
            DrawMapOverlay(m_floor, m_settings, ctx(), m_panel);
            DrawLargeMapMarkers(m_ents, m_route, m_settings, ctx());
        }
        // Outside a trial (no floor structure and no Sanctum_N zone) the dashboard must not
        // exist at all, not even as a stub. On trial entry the auto-show option opens it once;
        // mid-trial the hotkey rules.
        const bool inTrial = m_floor.structurePresent || m_view.floorNumArea > 0;
        if (inTrial && !m_wasInTrial && m_settings.dashboardAutoShow)
            m_settings.dashboardVisible = true;
        if (inTrial || (m_view.inGame && m_view.trialAbsent))
            m_wasInTrial = inTrial;
        const bool hadDashboard = m_settings.dashboardVisible;
        const bool hadTimers = m_settings.timerOverlayEnabled;
        if (inTrial)
            DrawDashboard(ctx()->Overlay, m_floor, m_res, m_settings);
        // Frozen during a pause and on a loading screen, gone once the player has left the game.
        const PluginSDK::GameState state = ctx()->Game.GetState();
        if (ctx()->Game.IsAttached() &&
            (state == PluginSDK::GameState::InGame || state == PluginSDK::GameState::Escape ||
             state == PluginSDK::GameState::AreaLoading))
            DrawTimerOverlay(ctx()->Overlay, m_tracker.GetOverlay(), m_settings, nowMs);
        // A window's title-bar X or gear menu (Close) turned its switch off: save it.
        if ((hadDashboard && !m_settings.dashboardVisible) || (hadTimers && !m_settings.timerOverlayEnabled))
            SaveSettings();
    }

private:
    Settings         m_settings;
    SettingsFile     m_settingsFile;
    bool             m_saveFailed = false;   // told once in the log
    std::mutex       m_settingsMutex;     // the settings tab's edits vs the worker's copies
    HotkeyEdge       m_hotkey;
    bool             m_wasInTrial = false;   // dashboard auto-show rising edge

    // What this tick's panel lookup resolved, for the [SekhemaDetect] line of the debug log. A
    // trial with hidden rooms reads struct=1 valid=0 classified=0 with a real layer shape until
    // rooms reveal.
    struct DetectDiag {
        uintptr_t node = 0;      // the accepted or last tried panel
        int  layers = 0;
        bool structPresent = false, valid = false;
        int  classified = 0;
        bool accepted = false, viaCached = false;
    };
    uint64_t m_lastDetectSig = ~0ull; // the state last logged (LogDetect, worker only)
    uint64_t m_lastDetectLogMs = 0;

    std::mutex   m_snapMutex;
    TickSnapshot m_snap;                  // latest published (worker -> render)
    uint64_t     m_snapSeq = 0;           // worker-side counter

    // Render thread only, down to m_dbgBossAlive.
    TickSnapshot     m_view;              // last consumed snapshot
    uint64_t         m_lastConsumedSeq = 0;
    TrialClock       m_clock;
    SekhemaFloor     m_floor;
    SekhemaResources m_res;
    std::optional<PlayerDefenses> m_defenses;   // of the last Trial read, kept after it for the Profiles tab
    std::string      m_defensesOf;              // the character they belong to
    TrialEntities    m_ents;
    CrystalRoute     m_route;
    uintptr_t        m_panel = 0;

    RunTracker  m_tracker;
    RunDatabase m_db;
    HistoryUIState m_hist;
    AfflictionIcons m_icons;
    int64_t     m_runId = -1, m_floorId = -1, m_roomId = -1;
    std::unordered_map<uint32_t, bool> m_dbgDoorState, m_dbgBossAlive;   // change-only debug dumps

    // Player position at the current room's start: stored by the render thread from tracker
    // events, read by the worker to tell the room's exit door from its entry.
    std::atomic<int> m_roomEntryGX{0}, m_roomEntryGY{0};

    std::thread       m_worker;
    std::atomic<bool> m_running{false};
    static constexpr DWORD kReadIntervalMs = 150;
    static constexpr float kScanRadiusRaw = 1200.0f;   // grid cells; a wide pre-filter, the region does the real cut

    // Worker only, down to m_areaFloorCache (ResetWorkerState runs before the worker starts).
    std::vector<int> m_cachedPath;        // panel index path a search found
    uint64_t m_lastAreaChange = ~0ull;
    int      m_discoverAttempts = 0;      // readable ticks without a panel
    int      m_searches = 0;              // tree searches since the panel was last there
    uint64_t m_nextSearchMs = 0;
    bool     m_noTrialThisArea = false;   // no panel here: not looked for until the area changes
    static constexpr int kSearchAfterAttempts = 6;

    ResourceBarMemo m_resourceBar;
    DefenseMemory m_defenseMemory;
    uint64_t m_defenseMissingSinceMs = 0;   // 0: every defence is known
    bool     m_defenseMissingTold = false;  // once in the log

    std::vector<GridPoint> m_exitPedestals;
    uint64_t m_pedestalsForArea = ~0ull;
    int m_lastRouteTermState = -1;

    struct KnownDoor { GridPoint at; bool open = false; };
    std::map<uint32_t, KnownDoor> m_doors;   // by entity id, so their order never changes
    uint64_t m_doorsForArea = ~0ull;

    RoomRegion m_region;
    const void* m_regionGrid = nullptr;   // the grid it was built from (its identity only)
    uint64_t m_regionForArea = ~0ull, m_regionSealSig = 0, m_regionBuildCount = 0;
    int m_regionAnchorX = 0, m_regionAnchorY = 0;
    RoutePlanner m_planner;               // keeps each crystal's walk distances between plans
    CrystalRoute m_workerRoute;           // route cache (worker-side)
    uint64_t m_routeSig = 0;
    int m_routeAnchorX = 0, m_routeAnchorY = 0;

    std::string m_areaIdCache;             // the area's zone id, "" while it could not be read
    int      m_areaFloorCache = 0;         // Trial floor parsed from it

    void StartWorker() {
        if (m_running.exchange(true)) return;
        m_worker = std::thread([this] { WorkerLoop(); });
    }
    void StopWorker() {
        if (!m_running.exchange(false)) return;
        if (m_worker.joinable()) m_worker.join();
    }

    // Before the worker starts: what an earlier run of it decided is void.
    void ResetWorkerState() {
        m_cachedPath.clear();
        m_lastAreaChange = ~0ull;
        m_areaIdCache.clear();
        m_areaFloorCache = 0;
        m_defenseMemory = DefenseMemory{};
        m_defenseMissingSinceMs = 0;
        m_defenseMissingTold = false;
        ResetDiscovery();
    }

    void ResetDiscovery() {
        m_discoverAttempts = 0;
        m_searches = 0;
        m_nextSearchMs = 0;
        m_noTrialThisArea = false;
    }

    // The zone id is known and names no trial zone (the trial's are Sanctum_1..4 and
    // Sanctum_N_Foyer_K).
    bool InOtherZone() const {
        return !m_areaIdCache.empty() && m_areaIdCache.find("Sanctum_") == std::string::npos;
    }

    void WorkerLoop() {
        while (m_running.load(std::memory_order_acquire)) {
            const DWORD t0 = GetTickCount();
            TickSnapshot snap;
            BuildSnapshot(snap);
            {
                std::lock_guard<std::mutex> lk(m_snapMutex);
                snap.seq = ++m_snapSeq;
                m_snap = std::move(snap);
            }
            const DWORD spent = GetTickCount() - t0;
            DWORD wait = (spent >= kReadIntervalMs) ? 25 : (kReadIntervalMs - spent);
            while (wait > 0 && m_running.load(std::memory_order_acquire)) {
                const DWORD step = wait < 25 ? wait : 25;
                Sleep(step);
                wait -= step;
            }
        }
    }

    void BuildSnapshot(TickSnapshot& snap) {
        if (!ctx() || !ctx()->Game.IsAttached() || !ctx()->Game.IsInGame())
            return;                        // inGame=false: tracker freezes
        snap.inGame = true;

        uint64_t ac = ctx()->Game.GetAreaChangeCounter();
        if (ac != m_lastAreaChange) {
            m_lastAreaChange = ac;
            m_areaIdCache.clear();
            m_areaFloorCache = 0;
            m_defenseMissingSinceMs = 0;
            ResetDiscovery();
        }
        snap.areaChangeCounter = m_lastAreaChange;

        bool dbgDetect;
        { std::lock_guard<std::mutex> lk(m_settingsMutex); dbgDetect = m_settings.timerDebugLog; }
        // The zone id comes before the panel search: only in a Sanctum zone is a floor without
        // known rooms accepted. The id can be empty for a moment after a zone change (always on
        // an older host): asked again until it is there, and what was decided without it is void.
        if (m_areaIdCache.empty()) {
            m_areaIdCache = ctx()->Game.GetAreaId();
            if (!m_areaIdCache.empty()) {
                m_areaFloorCache = ParseFloorFromAreaId(m_areaIdCache);
                ResetDiscovery();
            }
        }
        snap.areaId = m_areaIdCache;
        snap.floorNumArea = m_areaFloorCache;
        DetectDiag diag;
        snap.panel = FindTrialPanel(snap.floor, dbgDetect ? &diag : nullptr);
        // Out of the trial: in a zone that is none of its zones, or, without a zone id, when
        // the search found no panel. Never in a trial zone: a panel that cannot be read for a
        // while there must not end the run.
        snap.trialAbsent = !snap.floor.structurePresent && (InOtherZone() || m_noTrialThisArea);
        if (dbgDetect && !snap.floor.structurePresent) LogDetect(diag, snap, nullptr);
        if (!snap.floor.structurePresent && snap.floorNumArea == 0) return;

        // In a trial one host snapshot serves the pause flag, the player, the area level and the
        // entity scan. While only the zone tells the trial, its plain values are enough: the
        // filter (a type no trial has) keeps the entity copy empty.
        using PluginSDK::EntityType;
        const PluginSDK::Snapshot game = snap.floor.structurePresent
            ? ctx()->Game.GetSnapshot() : ctx()->Game.GetSnapshot(EntityType::DeliriumSpawner);
        snap.paused = game.IsPaused;
        if (!snap.floor.structurePresent) return;

        WeightProfile prof;
        bool haveProf = false, dbgLog = false;
        {
            std::lock_guard<std::mutex> lk(m_settingsMutex);
            if (const WeightProfile* p = m_settings.ActiveProfile()) { prof = *p; haveProf = true; }
            dbgLog = m_settings.timerDebugLog;
        }

        snap.res = ReadResources(ctx(), m_resourceBar, GetTickCount64());
        const PluginSDK::Entity& pl = game.Player;
        const uint64_t readMs = GetTickCount64();
        snap.defenses = m_defenseMemory.Update(ReadDefenses(ctx(), pl), readMs);
        TellMissingDefenses(snap.defenses, readMs);
        if (haveProf && snap.floor.valid)   // best-path/risk advice needs known room content
            Evaluate(snap.floor, prof, snap.defenses, snap.res);
        if (dbgDetect) LogDetect(diag, snap, haveProf ? &prof : nullptr);

        snap.pgx = static_cast<int>(pl.GridPositionX);
        snap.pgy = static_cast<int>(pl.GridPositionY);
        snap.playerHp = (pl.MaxHP > 0) ? pl.CurrentHP : -1;
        snap.charName = WideToUtf8(pl.PlayerName);
        snap.panelVisible = snap.panel != 0 && ctx()->Ui.IsVisible(snap.panel);
        snap.areaLevel = game.CurrentAreaLevel;

        const int floorNum = snap.floorNumArea ? snap.floorNumArea
                                               : FloorNumFromTileset(snap.floor.floorTileset);
        snap.ents = ScanTrialEntities(ctx(), game.Entities, pl.GridPositionX, pl.GridPositionY,
                                      kScanRadiusRaw, floorNum);

        // Every door seen in this area with its last known state: a state that cannot be read
        // for a moment is no closed door, and a door stays where it was when its entity leaves
        // the list (they are only there near the player). One never read counts as closed.
        if (m_doorsForArea != m_lastAreaChange) {
            m_doorsForArea = m_lastAreaChange;
            m_doors.clear();
        }
        for (auto& d : snap.ents.doors) {
            KnownDoor& door = m_doors[d.entityId];
            door.at = { static_cast<int>(d.gridX), static_cast<int>(d.gridY) };
            if (d.known) door.open = d.open;
            else d.open = door.open;
        }

        // The room region is kept: built again on an area or door change, and after a move of
        // more than 24 cells when that would give another room or the area's grid was replaced.
        uint64_t sealSig = 1469598103934665603ull;   // FNV offset
        const auto fold = [&sealSig](uint64_t v) { sealSig ^= v; sealSig *= 1099511628211ull; };
        for (const auto& [id, door] : m_doors) {
            fold((static_cast<uint64_t>(id) << 1) | (door.open ? 1u : 0u));
            fold((static_cast<uint64_t>(static_cast<uint32_t>(door.at.x)) << 32) | static_cast<uint32_t>(door.at.y));
        }
        bool regionStale = !m_region.valid ||
            m_regionForArea != m_lastAreaChange || m_regionSealSig != sealSig;
        if (!regionStale && (std::max)(std::abs(snap.pgx - m_regionAnchorX),
                                       std::abs(snap.pgy - m_regionAnchorY)) > 24) {
            if (m_region.Holds(pl.GridPositionX, pl.GridPositionY) &&
                ctx()->Terrain.GetWalkableGrid().Data() == m_regionGrid) {
                m_regionAnchorX = snap.pgx; m_regionAnchorY = snap.pgy;
            } else {
                regionStale = true;
            }
        }
        if (regionStale) {
            PluginSDK::WalkableGridHandle wg = ctx()->Terrain.GetWalkableGrid();
            if (wg.Valid()) {
                std::vector<DoorSeal> seals;
                seals.reserve(m_doors.size());
                for (const auto& [id, door] : m_doors) seals.push_back({ door.at, !door.open });
                m_region = BuildRoomRegion(wg.Data(), wg.Width(), wg.Height(),
                                           wg.SizeBytes(),
                                           pl.GridPositionX, pl.GridPositionY,
                                           seals, 3, 600);
                m_regionGrid = wg.Data();
                m_regionForArea = m_lastAreaChange;
                m_regionSealSig = sealSig;
                m_regionAnchorX = snap.pgx; m_regionAnchorY = snap.pgy;
                ++m_regionBuildCount;
            }
        }
        if (m_region.valid) {
            auto inRoom = [&](const TrialMarker& m) {
                return m_region.Contains(m.gridX, m.gridY, 3);
            };
            auto drop = [&](std::vector<TrialMarker>& v) {
                v.erase(std::remove_if(v.begin(), v.end(),
                        [&](const TrialMarker& m) { return !inRoom(m); }), v.end());
            };
            drop(snap.ents.crystals); drop(snap.ents.chests);
            drop(snap.ents.portals);  drop(snap.ents.levers);
        }

        if (!snap.ents.crystals.empty()) {
            // A new plan only when crystals, doors or region change, or the player moved enough
            // to visibly date the first leg.
            uint64_t routeSig = 1469598103934665603ull;
            for (const auto& c : snap.ents.crystals) {
                routeSig ^= c.entityId; routeSig *= 1099511628211ull;
            }
            routeSig ^= sealSig; routeSig *= 1099511628211ull;
            routeSig ^= m_regionBuildCount; routeSig *= 1099511628211ull;
            const bool routeStale = m_routeSig != routeSig ||
                (std::max)(std::abs(snap.pgx - m_routeAnchorX),
                           std::abs(snap.pgy - m_routeAnchorY)) > 6;
            if (routeStale) {
                m_routeSig = routeSig;
                m_routeAnchorX = snap.pgx; m_routeAnchorY = snap.pgy;

                if (m_pedestalsForArea != m_lastAreaChange) {
                    m_pedestalsForArea = m_lastAreaChange;
                    m_exitPedestals.clear();
                    constexpr int kTileCenter = 11;   // a tgt location is its 23x23 tile's corner
                    ctx()->Terrain.EnumerateTgtLocations(
                        [&](const PluginSDK::TgtLocation& t) -> bool {
                            // The path varies per floor (.../KethAscendancy/pedestal_01,
                            // .../Level_4/Features/Pedestal_01, .../Level_1/feature/pedestal_02):
                            // matched loosely.
                            std::string lp = LowerCopy(t.Path);
                            if (lp.find("kethascendancy") != std::string::npos &&
                                lp.find("pedestal_") != std::string::npos)
                                m_exitPedestals.push_back(
                                    { static_cast<int>(t.X) + kTileCenter,
                                      static_cast<int>(t.Y) + kTileCenter });
                            return true;
                        });
                    if (dbgLog) {
                        char buf[192];
                        snprintf(buf, sizeof(buf), "[SekhemaRoute] pedestal hints in area: %zu",
                                 m_exitPedestals.size());
                        ctx()->Log.Info(buf);
                        for (const auto& p : m_exitPedestals) {
                            snprintf(buf, sizeof(buf),
                                     "[SekhemaRoute] pedestal at %d,%d (player %d,%d)",
                                     p.x, p.y, snap.pgx, snap.pgy);
                            ctx()->Log.Info(buf);
                        }
                    }
                }

                const PluginSDK::HeightGridHandle heights = ctx()->Terrain.GetHeightGrid();
                m_workerRoute = ComputeCrystalRoute(m_planner, snap.ents.crystals, snap.ents.doors,
                                                    m_exitPedestals, m_region, m_regionBuildCount,
                                                    { heights.Data(), heights.Width(), heights.Height() },
                                                    snap.pgx, snap.pgy,
                                                    m_roomEntryGX.load(std::memory_order_relaxed),
                                                    m_roomEntryGY.load(std::memory_order_relaxed));

                const int termState =
                    m_workerRoute.stops.empty() ? -1 : (m_workerRoute.hasDoor ? 1 : 0);
                if (dbgLog && termState >= 0 && termState != m_lastRouteTermState) {
                    char buf[160];
                    snprintf(buf, sizeof(buf),
                             "[SekhemaRoute] terminal=%s at %d,%d walkable=%d stops=%zu",
                             m_workerRoute.hasDoor ? "yes" : "NO",
                             m_workerRoute.doorPoint.at.x, m_workerRoute.doorPoint.at.y,
                             m_workerRoute.walkable ? 1 : 0, m_workerRoute.stops.size());
                    ctx()->Log.Info(buf);
                }
                m_lastRouteTermState = termState;
            }
            snap.route = m_workerRoute;
        } else {
            m_workerRoute = CrystalRoute{};
            m_routeSig = 0;
            m_planner.Clear();
        }
    }

    void TickRunTracker(const TickSnapshot& s, uint64_t nowMs) {
        TrackerInput tin;
        tin.nowMs = nowMs;   // the trial clock: it holds while the game is paused
        tin.inGame = s.inGame;
        tin.areaChangeCounter = s.areaChangeCounter;
        // The structure is enough, not `valid`: a trial with hidden rooms is timed too (its rooms
        // are labelled "?" until they reveal), because the room flow follows choices, doors and
        // bosses, never room contents.
        tin.floorValid = s.floor.structurePresent;
        tin.trialAbsent = s.inGame && s.trialAbsent;
        if (s.floor.structurePresent) {
            tin.floorNum   = s.floorNumArea ? s.floorNumArea
                                            : FloorNumFromTileset(s.floor.floorTileset);
            tin.floorName  = !s.floor.floorTileset.empty()
                                 ? s.floor.floorTileset
                                 : std::string(FloorNameFromNum(tin.floorNum));
            tin.layerCount = static_cast<int>(s.floor.layers.size());
            tin.choicesMade = s.floor.playerLayer + 1;
            for (int l = 0; l < tin.layerCount && l < 8; ++l) {
                const auto& L = s.floor.layers[l];
                for (int r = 0; r < static_cast<int>(L.size()); ++r)
                    if (L[r].isChosen) { tin.choices[l] = r; break; }
                const SekhemaRoom* node = nullptr;
                int idx = tin.choices[l];
                if (idx >= 0 && idx < static_cast<int>(L.size()))
                    node = &L[idx];
                else if (l == tin.layerCount - 1 && !L.empty())
                    node = &L[0];                       // boss layer: single node, never commits
                if (node) {
                    tin.rooms[l] = { node->roomType, node->affliction, node->reward };
                } else if (!L.empty()) {
                    // Not committed yet (the floor's first room commits late): a type that every
                    // candidate of the layer shares is shown until the commit relabels the room.
                    const std::string& t0 = L[0].roomType;
                    bool same = !t0.empty();
                    for (const auto& r : L)
                        if (r.roomType != t0) { same = false; break; }
                    if (same) tin.rooms[l].type = t0;
                }
            }
            if (s.res.valid && s.res.honourMax > 0) tin.honour = s.res.honourCurrent;
            tin.panelVisible = s.panelVisible;
            tin.playerHp = s.playerHp;
            tin.playerX = static_cast<float>(s.pgx);
            tin.playerY = static_cast<float>(s.pgy);
            tin.charName = s.charName;
            tin.areaLevel = s.areaLevel;
            tin.doors.reserve(s.ents.doors.size());
            for (const auto& d : s.ents.doors)
                if (d.known) tin.doors.push_back({ d.entityId, d.kind, d.open });
            tin.bosses.reserve(s.ents.bosses.size());
            for (const auto& b : s.ents.bosses)
                tin.bosses.push_back({ b.entityId, b.alive, b.gridX, b.gridY });
            // Logged on a change only: a line per tick would flood the log.
            if (m_settings.timerDebugLog) {
                for (const auto& d : s.ents.doors) {
                    if (!d.known) continue;
                    auto it = m_dbgDoorState.find(d.entityId);
                    if (it != m_dbgDoorState.end() && it->second == d.open) continue;
                    m_dbgDoorState[d.entityId] = d.open;
                    char buf[160];
                    snprintf(buf, sizeof(buf), "[SekhemaTimer] door id=%u kind=%s open=%d",
                             d.entityId, d.debugName, d.open ? 1 : 0);
                    ctx()->Log.Info(buf);
                }
                for (const auto& b : s.ents.bosses) {
                    auto it = m_dbgBossAlive.find(b.entityId);
                    if (it != m_dbgBossAlive.end() && it->second == b.alive) continue;
                    m_dbgBossAlive[b.entityId] = b.alive;
                    char buf[160];
                    snprintf(buf, sizeof(buf), "[SekhemaTimer] boss id=%u hp=%d/%d alive=%d",
                             b.entityId, b.hp, b.maxHp, b.alive ? 1 : 0);
                    ctx()->Log.Info(buf);
                }
            }
        }
        std::vector<TrackerEvent> events;
        m_tracker.Tick(tin, events);
        for (const auto& ev : events) {
            if (ev.type == TrackerEvent::Type::RoomEntered ||
                ev.type == TrackerEvent::Type::FloorEntered) {
                m_roomEntryGX.store(s.pgx, std::memory_order_relaxed);
                m_roomEntryGY.store(s.pgy, std::memory_order_relaxed);
            }
        }
        ApplyTrackerEvents(events);
    }

    // The events of one moment (a floor change is three) are one commit.
    void ApplyTrackerEvents(const std::vector<TrackerEvent>& events) {
        if (events.empty()) return;
        RunDatabase::Batch batch(m_db);
        // The History tab shows an expanded run as it goes; the list only starts and ends.
        if (m_runId >= 0 && m_hist.expandedRun == m_runId) m_hist.dirty = true;
        for (const auto& ev : events) ApplyTrackerEvent(ev);
    }

    // The values kept after a Trial belong to one character: another one's would give wrong weights
    // on the Profiles tab. Only the name is needed: the filter leaves (almost) every entity out of the copy.
    void ForgetOtherCharacter() {
        if (!m_defenses || m_floor.structurePresent) return;
        const std::string name = WideToUtf8(ctx()->Game.GetSnapshot(PluginSDK::EntityType::DeliriumSpawner).Player.PlayerName);
        if (!name.empty() && name != m_defensesOf) m_defenses.reset();
    }

    // The plugin is being turned off: the open run ends as leaving the trial ends it, and
    // nothing of this session is left for the next one (the plugin object lives on).
    void EndRecording() {
        std::vector<TrackerEvent> events;
        m_tracker.Finish(m_clock.Now(), events);
        ApplyTrackerEvents(events);
        m_tracker = RunTracker{};
        m_runId = m_floorId = m_roomId = -1;
        m_view = TickSnapshot{};
        m_lastConsumedSeq = m_snap.seq;
        m_floor = SekhemaFloor{};
        m_res = SekhemaResources{};
        m_defenses.reset();
        m_ents = TrialEntities{};
        m_route = CrystalRoute{};
        m_panel = 0;
        m_wasInTrial = false;
    }

    void ApplyTrackerEvent(const TrackerEvent& ev) {
        using T = TrackerEvent::Type;
        if (m_settings.timerDebugLog) {
            static const char* kNames[] = { "RunStarted", "FloorEntered", "RoomEntered",
                "RoomRelabeled", "RoomStartAdjusted", "RoomCleared", "FloorBossKilled",
                "FloorExited", "RunEnded" };
            char buf[256];
            snprintf(buf, sizeof(buf),
                     "[SekhemaTimer] %s floor=%d(%s) layer=%d idx=%d type='%s' status='%s' at=%llu",
                     kNames[static_cast<int>(ev.type)], ev.floorNum, ev.floorName.c_str(),
                     ev.layer, ev.roomIdx, ev.info.type.c_str(), ev.runStatus.c_str(),
                     static_cast<unsigned long long>(ev.atMs));
            ctx()->Log.Info(buf);
        }
        switch (ev.type) {
        case T::RunStarted:
            m_runId = m_db.BeginRun(ev.charName, ev.areaLevel, ev.atMs);
            m_hist.dirty = true;
            break;
        case T::FloorEntered:
            m_floorId = m_db.BeginFloor(m_runId, ev.floorNum, ev.floorName, ev.atMs);
            break;
        case T::RoomEntered:
            m_roomId = m_db.BeginRoom(m_floorId, ev.layer, ev.roomIdx, ev.info, ev.atMs, ev.isBoss);
            break;
        case T::RoomRelabeled:
            m_db.RelabelRoom(m_roomId, ev.layer, ev.roomIdx, ev.info);
            break;
        case T::RoomStartAdjusted:
            m_db.UpdateRoomStart(m_roomId, ev.atMs);
            break;
        case T::RoomCleared:
            m_db.EndRoom(m_roomId, ev.atMs);
            break;
        case T::FloorBossKilled:
            m_db.SetFloorBossKilled(m_floorId, ev.atMs);
            break;
        case T::FloorExited:
            m_db.EndFloor(m_floorId, ev.atMs, ev.roomsCleared);
            m_floorId = -1; m_roomId = -1;
            break;
        case T::RunEnded:
            m_db.EndRun(m_runId, ev.atMs, ev.runStatus, ev.floorsDone, ev.lastFloor, ev.honourEnd);
            m_runId = -1;
            m_hist.dirty = true;
            break;
        }
    }

    // The top UI element above `node`: the trial panel lies under it, not under the roots the
    // SDK names (the HUD, the inventory panel). 0 when there is none or the game's memory cannot
    // be read now.
    uintptr_t WalkUpToRoot(uintptr_t node) {
        for (int i = 0; i < 24; ++i) {
            if (!LooksHeap(node)) return 0;
            const PluginSDK::UiElement element = ctx()->Ui.Read(node);
            if (!element.Valid) return 0;
            const uintptr_t p = element.ParentAddress;
            if (!LooksHeap(p) || p == node) break;
            node = p;
        }
        return node;
    }

    // Breadth-first search below `root` for the first element that resolves a floor with known
    // rooms: the cheap ProbeFloor first, then a full read, which rejects coincidental matches.
    // With `acceptStructure` the first element that resolves only a layer graph is the answer
    // when no floor has known rooms. Returns the element and its index path, 0 for none.
    uintptr_t BfsFindPanel(uintptr_t root, bool acceptStructure, std::vector<int>& outPath,
                           SekhemaFloor& outFloor) {
        uintptr_t structural = 0;
        struct N { uintptr_t a; std::vector<int> p; int d; };
        std::queue<N> q;
        q.push({root, {}, 0});
        int visited = 0;
        while (!q.empty() && visited < 60000) {
            if (!m_running.load(std::memory_order_acquire)) return 0;   // fast shutdown
            N n = std::move(q.front()); q.pop(); ++visited;
            if (ctx()->Sekhema.ProbeFloor(n.a) > 0) {
                SekhemaFloor f = SekhemaReader::Read(n.a, ctx());
                if (f.valid) { outPath = n.p; outFloor = std::move(f); return n.a; }
                if (acceptStructure && !structural && f.structurePresent) {
                    structural = n.a; outPath = n.p; outFloor = std::move(f);
                }
            }
            if (n.d >= 6) continue;   // the panel sits at depth ~2
            int cc = ctx()->Ui.Read(n.a).ChildCount;
            if (cc < 0) cc = 0;
            if (cc > 512) cc = 512;
            for (int i = 0; i < cc; ++i) {
                uintptr_t c = ctx()->Ui.GetChildAt(n.a, i);
                if (LooksHeap(c)) {
                    std::vector<int> np = n.p; np.push_back(i);
                    q.push({c, std::move(np), n.d + 1});
                }
            }
        }
        return structural;
    }

    // A value that stays unread for a while counts as 0, and the weights computed from it are wrong.
    void TellMissingDefenses(const PlayerDefenses& d, uint64_t nowMs) {
        std::string missing;
        const auto add = [&missing](bool known, const char* what) {
            if (!known) missing += (missing.empty() ? "" : ", ") + std::string(what);
        };
        add(d.vitalsKnown, "life and energy shield");
        add(d.armourKnown, "armour");
        add(d.evasionKnown, "evasion");
        add(d.queenKnown, "whether you wear Queen of the Forest");
        if (missing.empty()) { m_defenseMissingSinceMs = 0; return; }
        if (!m_defenseMissingSinceMs) m_defenseMissingSinceMs = nowMs;
        if (m_defenseMissingTold || nowMs - m_defenseMissingSinceMs < DefenseMemory::kHoldMs) return;
        m_defenseMissingTold = true;
        ctx()->Log.Warn(("SekhemaHelper: could not read these values of your character: " + missing +
                         ". They count as 0 (or not worn), so the computed weights marked with \"?\" on the Profiles tab "
                         "can be wrong. This mostly happens after a game update: update the plugin in the Plugin Manager. "
                         "Until then correct these weights with your own numbers on the Profiles tab.").c_str());
    }

    // The defences and what the four curses that take them away weigh: the computed part, then the
    // number on the Profiles tab. "?": not known.
    static std::string DefenseDiag(const PlayerDefenses& d, const WeightProfile* profile) {
        const auto value = [](int v, bool known) { return known ? std::to_string(v) : std::string("?"); };
        std::string out = " life=" + value(d.life, d.vitalsKnown) + " es=" + value(d.energyShield, d.vitalsKnown) +
                          " armour=" + value(d.armour, d.armourKnown) + " evasion=" + value(d.evasion, d.evasionKnown) +
                          " queen=" + value(d.hasQueenOfTheForest ? 1 : 0, d.queenKnown);
        if (!profile) return out;
        out += " weights=[";
        const char* sep = "";
        for (const char* name : { "Sharpened Arrowhead", "Iron Manacles", "Shattered Shield", "Corrosive Concoction" }) {
            const auto computed = WeightFromDefences(name, d);
            const auto number = profile->afflictionWeights.find(name);
            char buf[96];
            snprintf(buf, sizeof(buf), "%s%s %ld%s%+.0f", sep, name, computed ? std::lround(computed->weight) : 0L,
                     computed && computed->known ? "" : "?",
                     number == profile->afflictionWeights.end() ? 0.0f : number->second);
            out += buf;
            sep = ", ";
        }
        return out + "]";
    }

    // `profile`: null when no floor or no profile was read, and no weights then.
    void LogDetect(const DetectDiag& d, const TickSnapshot& snap, const WeightProfile* profile) {
        // Counted by kind: only room types carry the tileset, the floor number's fallback.
        int types = 0, affl = 0, rew = 0;
        for (const auto& L : snap.floor.layers)
            for (const auto& r : L) {
                if (!r.roomType.empty())   ++types;
                if (!r.affliction.empty()) ++affl;
                if (!r.reward.empty())     ++rew;
            }
        const int fnum = FloorNumFromTileset(snap.floor.floorTileset);

        uint64_t sig = 1469598103934665603ull;
        auto fold = [&](uint64_t v) { sig ^= v; sig *= 1099511628211ull; };
        fold(d.node); fold(static_cast<uint64_t>(d.layers));
        fold(d.structPresent ? 1u : 0u); fold(d.valid ? 2u : 0u);
        fold(static_cast<uint64_t>(d.classified));
        fold(static_cast<uint64_t>(types)); fold(static_cast<uint64_t>(affl));
        fold(static_cast<uint64_t>(rew));   fold(static_cast<uint64_t>(fnum));
        fold(static_cast<uint64_t>(snap.floorNumArea));
        fold(d.accepted ? 1u : 0u); fold(d.viaCached ? 1u : 0u);
        fold(m_noTrialThisArea ? 1u : 0u); fold(snap.areaChangeCounter);
        // Whether the defences are known, not their values: those change all the time.
        fold(snap.defenses.vitalsKnown ? 1u : 0u); fold(snap.defenses.armourKnown ? 1u : 0u);
        fold(snap.defenses.evasionKnown ? 1u : 0u); fold(snap.defenses.queenKnown ? 1u : 0u);
        // On a change, and every 3 s without one: an unchanged state (classified stuck at 0
        // through the whole first room) must not look like a log that stopped.
        const bool changed   = (sig != m_lastDetectSig);
        const uint64_t nowMs = GetTickCount64();
        const bool heartbeat = (nowMs - m_lastDetectLogMs) >= 3000;
        if (!changed && !heartbeat) return;
        m_lastDetectSig = sig;
        m_lastDetectLogMs = nowMs;

        // Rooms per layer; a real floor looks like 1/3/4/4/5/6/6/1.
        char shape[128]; int off = 0; shape[0] = 0;
        const char* sep = "";
        for (size_t i = 0; i < snap.floor.layers.size() &&
                           off < static_cast<int>(sizeof(shape)) - 8; ++i) {
            off += snprintf(shape + off, sizeof(shape) - off, "%s%d", sep,
                            static_cast<int>(snap.floor.layers[i].size()));
            sep = "/";
        }

        char buf[448];
        snprintf(buf, sizeof(buf),
            "[SekhemaDetect] area=%llu areaId='%s' floorArea=%d node=0x%llx layers=%d "
            "struct=%d valid=%d classified=%d tileset='%s' floorNum=%d types=%d affl=%d rew=%d "
            "accepted=%d cached=%d standDown=%d attempts=%d shape=[%s]",
            static_cast<unsigned long long>(snap.areaChangeCounter),
            snap.areaId.c_str(), snap.floorNumArea,
            static_cast<unsigned long long>(d.node), d.layers,
            d.structPresent ? 1 : 0, d.valid ? 1 : 0, d.classified,
            snap.floor.floorTileset.c_str(), fnum, types, affl, rew,
            d.accepted ? 1 : 0, d.viaCached ? 1 : 0,
            m_noTrialThisArea ? 1 : 0, m_discoverAttempts, shape);
        std::string line = buf;
        if (snap.floor.structurePresent) line += DefenseDiag(snap.defenses, profile);
        ctx()->Log.Info(line.c_str());
    }

    // Resolve the trial panel: the host's own panel (told by what it is; 0 under a controller or
    // while no floor is loaded), then the path an earlier search found, then a search of the
    // whole UI tree. Inside a Sanctum zone a graph that resolves STRUCTURALLY (>=2 layers) is
    // enough, so a rooms-hidden trial ("The Burden of Leadership": "Rooms are unknown on the
    // Trial Map") is detected on first entry; anywhere else an element must resolve a CLASSIFIED
    // floor, so a coincidental floor-pointer match draws nothing.
    uintptr_t FindTrialPanel(SekhemaFloor& outFloor, DetectDiag* diag = nullptr) {
        if (m_noTrialThisArea) return 0;

        // Refused memory reads say nothing about the panel: the tick is no attempt.
        const uintptr_t root = WalkUpToRoot(ctx()->Ui.GetUiRoot());
        if (!root) return 0;

        const bool sanctumZone = m_areaFloorCache > 0;
        auto tryPanel = [&](uintptr_t panel, bool cached) -> uintptr_t {
            if (!LooksHeap(panel)) return 0;
            SekhemaFloor f = SekhemaReader::Read(panel, ctx());
            if (diag) {
                diag->node = panel; diag->layers = static_cast<int>(f.layers.size());
                diag->structPresent = f.structurePresent; diag->valid = f.valid;
                diag->classified = f.classifiedRooms; diag->viaCached = cached;
            }
            if (f.structurePresent && (sanctumZone || f.valid)) {
                ResetDiscovery();
                outFloor = std::move(f);
                if (diag) diag->accepted = true;
                return panel;
            }
            return 0;
        };

        if (uintptr_t p = tryPanel(ctx()->Sekhema.GetPanel(), false)) return p;
        if (!m_cachedPath.empty())
            if (uintptr_t p = tryPanel(ctx()->Ui.FollowPath(root, m_cachedPath.data(),
                                                            static_cast<int>(m_cachedPath.size())), true))
                return p;

        // In a zone that is no trial zone one look is enough.
        if (InOtherZone()) { m_noTrialThisArea = true; return 0; }

        // The search walks up to 60000 elements (about 0.3 s on this thread): once after a short
        // settle, and in a Sanctum zone, where the panel must be, again at growing intervals.
        if (++m_discoverAttempts < kSearchAfterAttempts) return 0;
        const uint64_t nowMs = GetTickCount64();
        if (nowMs < m_nextSearchMs) return 0;
        std::vector<int> found;
        SekhemaFloor floor;
        const uintptr_t panel = BfsFindPanel(root, sanctumZone, found, floor);
        if (!m_running.load(std::memory_order_acquire)) return 0;   // cut by the shutdown: no answer
        if (panel) {
            m_cachedPath = std::move(found);
            ResetDiscovery();
            if (diag) {
                diag->accepted = true; diag->node = panel;
                diag->layers = static_cast<int>(floor.layers.size());
                diag->structPresent = floor.structurePresent; diag->valid = floor.valid;
                diag->classified = floor.classifiedRooms;
            }
            outFloor = std::move(floor);
            return panel;
        }
        if (sanctumZone) {
            static constexpr uint64_t kSearchAgainMs[] = { 5000, 15000, 60000 };
            m_nextSearchMs = nowMs + kSearchAgainMs[(std::min)(m_searches, 2)];
            ++m_searches;
        } else {
            m_noTrialThisArea = true;
        }
        return 0;
    }
};

} // namespace sekhema

extern "C" PLUGIN_API PluginSDK::Plugin* CreatePlugin()              { return new sekhema::SekhemaHelperPlugin(); }
extern "C" PLUGIN_API void               DestroyPlugin(PluginSDK::Plugin* p) { delete p; }

// Plugin info: the host checks it before CreatePlugin; the publish tool reads it.
POEFIXER_PLUGIN_INFO(
    "SekhemaHelper",
    "Sekhema Helper",
    "1.1.1",
    "POEFixer",
    "Trial of the Sekhemas helper: scores every room, recommends the best route to the boss and marks it on the in-game map.")
