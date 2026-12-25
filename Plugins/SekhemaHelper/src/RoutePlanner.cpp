#include "RoutePlanner.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <utility>

namespace sekhema {

static const int OX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
static const int OY[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
static const float OD[8] = { 1.0f, 1.41421356f, 1.0f, 1.41421356f,
                             1.0f, 1.41421356f, 1.0f, 1.41421356f };
static constexpr float kInf = std::numeric_limits<float>::infinity();

// Moves `p` to the nearest in-room cell; false when none is within `maxR`.
static bool SnapToRoom(const RoomRegion& rg, GridPoint& p, int maxR) {
    if (rg.CoarseInRoom(p)) return true;
    for (int r = 1; r <= maxR; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                GridPoint n{ p.x + dx, p.y + dy };
                if (rg.CoarseInRoom(n)) { p = n; return true; }
            }
    return false;
}

void RoutePlanner::TakeRegion(const RoomRegion& rg, uint64_t regionId) {
    if (m_hasRegion && m_regionId == regionId) return;
    m_fields.clear();
    m_hasRegion = true;
    m_regionId = regionId;
    int x0 = rg.cw, y0 = rg.ch, x1 = -1, y1 = -1;
    for (int y = 0; y < rg.ch; ++y)
        for (int x = 0; x < rg.cw; ++x) {
            if (rg.inRoom[static_cast<size_t>(y) * rg.cw + x] == 0) continue;
            x0 = std::min(x0, x); x1 = std::max(x1, x);
            y0 = std::min(y0, y); y1 = y;
        }
    m_boxX = x0; m_boxY = y0;
    m_boxW = std::max(0, x1 - x0 + 1);
    m_boxH = std::max(0, y1 - y0 + 1);
}

void RoutePlanner::BuildField(const RoomRegion& rg, Field& f) const {
    const auto inRoom = [&](int x, int y) {
        return static_cast<unsigned>(x) < static_cast<unsigned>(m_boxW) &&
               static_cast<unsigned>(y) < static_cast<unsigned>(m_boxH) &&
               rg.inRoom[static_cast<size_t>(y + m_boxY) * rg.cw + (x + m_boxX)] != 0;
    };
    const size_t cells = static_cast<size_t>(m_boxW) * m_boxH;
    f.dist.assign(cells, kInf);

    using QE = std::pair<float, int>;
    std::priority_queue<QE, std::vector<QE>, std::greater<QE>> pq;
    const int tIdx = Cell(f.target);
    f.dist[tIdx] = 0.0f;
    pq.push({ 0.0f, tIdx });
    while (!pq.empty()) {
        const float d = pq.top().first;
        const int uIdx = pq.top().second;
        pq.pop();
        if (d > f.dist[uIdx]) continue;
        const int ux = uIdx % m_boxW, uy = uIdx / m_boxW;
        for (int i = 0; i < 8; ++i) {
            const int nx = ux + OX[i], ny = uy + OY[i];
            if (!inRoom(nx, ny)) continue;
            const int nIdx = ny * m_boxW + nx;
            const float nd = d + OD[i];
            if (nd < f.dist[nIdx]) { f.dist[nIdx] = nd; pq.push({ nd, nIdx }); }
        }
    }

    f.dir.assign(cells, 0);
    for (int y = 0; y < m_boxH; ++y)
        for (int x = 0; x < m_boxW; ++x) {
            const int idx = y * m_boxW + x;
            if (f.dist[idx] == kInf) continue;
            float best = f.dist[idx];
            int bestDir = 0;
            for (int i = 0; i < 8; ++i) {
                const int nx = x + OX[i], ny = y + OY[i];
                if (static_cast<unsigned>(nx) >= static_cast<unsigned>(m_boxW) ||
                    static_cast<unsigned>(ny) >= static_cast<unsigned>(m_boxH)) continue;
                const float nd = f.dist[ny * m_boxW + nx];
                if (nd < best) { best = nd; bestDir = i + 1; }
            }
            f.dir[idx] = static_cast<uint8_t>(bestDir);
        }
}

// The field of the in-room cell nearest `target`; nullptr when none is within `snapRadius`.
const RoutePlanner::Field* RoutePlanner::FieldFor(const RoomRegion& rg, GridPoint target, int snapRadius) {
    if (!SnapToRoom(rg, target, snapRadius)) return nullptr;
    Field& f = m_fields[Cell(target)];
    if (f.dist.empty()) {
        f.target = target;
        BuildField(rg, f);
    }
    f.plan = m_plan;
    return &f;
}

// Walk `f.dir` from the in-room cell `cur` to the field's target, appending RAW points.
bool RoutePlanner::Walk(const RoomRegion& rg, const Field& f, GridPoint cur, std::vector<GridPoint>& out) const {
    int guard = m_boxW * m_boxH + 8;
    while (!(cur.x == f.target.x && cur.y == f.target.y) && guard-- > 0) {
        const uint8_t d = f.dir[Cell(cur)];
        if (d == 0) break;
        cur = { cur.x + OX[d - 1], cur.y + OY[d - 1] };
        out.push_back(rg.ToRawCenter(cur));
    }
    return cur.x == f.target.x && cur.y == f.target.y;
}

// Visit order: exact Held-Karp (start = player, terminal = door when `toDoor` has values) for
// n <= 12; nearest-neighbour by walk distance beyond that. `between[i * n + j]` = walk i -> j.
static std::vector<int> VisitOrder(const std::vector<float>& fromPlayer, const std::vector<float>& between,
                                   const std::vector<float>& toDoor) {
    const int n = static_cast<int>(fromPlayer.size());
    std::vector<int> order;
    if (n <= 12) {
        const int FULL = 1 << n;
        std::vector<float>  dp(static_cast<size_t>(FULL) * n, kInf);
        std::vector<int8_t> par(static_cast<size_t>(FULL) * n, -1);
        const auto at = [n](int mask, int i) { return static_cast<size_t>(mask) * n + i; };
        for (int i = 0; i < n; ++i) dp[at(1 << i, i)] = fromPlayer[i];
        for (int mask = 1; mask < FULL; ++mask)
            for (int i = 0; i < n; ++i) {
                const float d = dp[at(mask, i)];
                if (!(mask & (1 << i)) || d == kInf) continue;
                for (int j = 0; j < n; ++j) {
                    if (mask & (1 << j)) continue;
                    const float nd = d + between[static_cast<size_t>(i) * n + j];
                    const size_t to = at(mask | (1 << j), j);
                    if (nd < dp[to]) { dp[to] = nd; par[to] = static_cast<int8_t>(i); }
                }
            }
        int bestEnd = -1; float bestCost = kInf;
        for (int i = 0; i < n; ++i) {
            if (dp[at(FULL - 1, i)] == kInf) continue;
            const float cost = dp[at(FULL - 1, i)] + (toDoor.empty() ? 0.0f : toDoor[i]);
            if (cost < bestCost) { bestCost = cost; bestEnd = i; }
        }
        for (int mask = FULL - 1, cur = bestEnd; cur >= 0; ) {
            order.push_back(cur);
            const int previous = par[at(mask, cur)];
            mask &= ~(1 << cur);
            cur = previous;
        }
        std::reverse(order.begin(), order.end());
        if (!order.empty()) return order;
    }
    std::vector<bool> used(n, false);
    std::vector<float> from = fromPlayer;
    for (int step = 0; step < n; ++step) {
        float best = kInf; int next = -1;
        for (int i = 0; i < n; ++i)
            if (!used[i] && from[i] < best) { best = from[i]; next = i; }
        if (next < 0) break;
        used[next] = true;
        order.push_back(next);
        for (int i = 0; i < n; ++i) from[i] = between[static_cast<size_t>(next) * n + i];
    }
    return order;
}

PlannedRoute RoutePlanner::Plan(const RoomRegion& rg, uint64_t regionId, GridPoint playerRaw,
                                const std::vector<GridPoint>& crystalsRaw, const GridPoint* door) {
    PlannedRoute out;
    if (crystalsRaw.empty()) return out;

    const auto straight = [&] {   // no way to walk: the crystals in their given order
        out.polyline.push_back(playerRaw);
        for (const auto& c : crystalsRaw) { out.polyline.push_back(c); out.stops.push_back(c); }
    };
    if (!rg.valid) {
        straight();
        if (door) { out.hasDoor = true; out.doorPoint = *door; out.polyline.push_back(*door); }
        return out;
    }
    const auto coarse = [&rg](GridPoint raw) { return rg.ToCoarse(static_cast<float>(raw.x), static_cast<float>(raw.y)); };
    GridPoint playerC = coarse(playerRaw);
    if (!SnapToRoom(rg, playerC, 6)) { straight(); return out; }

    TakeRegion(rg, regionId);
    ++m_plan;

    // Snap radius 4 for a crystal: enough for its pedestal's unwalkable footprint, small enough
    // not to take a crystal behind a thin wall for one of this room. The room is one component,
    // so a target that snaps into it can be walked to from everywhere in it.
    struct Target { GridPoint raw; const Field* field; };
    std::vector<Target> ts;
    ts.reserve(crystalsRaw.size());
    for (const auto& c : crystalsRaw)
        if (const Field* f = FieldFor(rg, coarse(c), 4)) ts.push_back({ c, f });
    if (ts.empty()) { straight(); return out; }

    // The door's cell is sealed, or the end is a pedestal well BEHIND the sealed gate: a
    // generous snap lands on the gate's near side.
    const Field* doorField = door ? FieldFor(rg, coarse(*door), 16) : nullptr;
    if (doorField) { out.hasDoor = true; out.doorPoint = *door; }

    const int n = static_cast<int>(ts.size());
    std::vector<float> fromPlayer(n), between(static_cast<size_t>(n) * n, 0.0f), toDoor(doorField ? n : 0);
    for (int i = 0; i < n; ++i) {
        fromPlayer[i] = ts[i].field->dist[Cell(playerC)];
        for (int j = 0; j < n; ++j)
            if (i != j) between[static_cast<size_t>(i) * n + j] = ts[j].field->dist[Cell(ts[i].field->target)];
        if (doorField) toDoor[i] = doorField->dist[Cell(ts[i].field->target)];
    }

    out.walkable = ts.size() == crystalsRaw.size();
    out.polyline.push_back(rg.ToRawCenter(playerC));
    GridPoint cur = playerC;
    for (int oi : VisitOrder(fromPlayer, between, toDoor)) {
        if (!Walk(rg, *ts[oi].field, cur, out.polyline)) out.walkable = false;
        cur = ts[oi].field->target;
        out.stops.push_back(ts[oi].raw);
        out.polyline.push_back(ts[oi].raw);               // to the crystal on its pedestal
        out.polyline.push_back(rg.ToRawCenter(cur));      // and back to the walkable cell
    }
    if (doorField) {
        if (!Walk(rg, *doorField, cur, out.polyline)) out.walkable = false;
        out.polyline.push_back(out.doorPoint);
    }

    // The fields of targets that are gone (collected crystals).
    std::erase_if(m_fields, [this](const auto& entry) { return entry.second.plan != m_plan; });
    return out;
}

} // namespace sekhema
