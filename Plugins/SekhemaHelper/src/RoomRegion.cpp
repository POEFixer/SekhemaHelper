#include "RoomRegion.h"
#include <algorithm>

namespace sekhema {

static inline bool RawWalkable(const uint8_t* grid, int w, int h, std::size_t sizeBytes,
                               int x, int y) {
    if (static_cast<unsigned>(x) >= static_cast<unsigned>(w) ||
        static_cast<unsigned>(y) >= static_cast<unsigned>(h)) return false;
    const std::size_t idx = (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + x) / 2;
    if (idx >= sizeBytes) return false;
    const int shift = (x & 1) ? 4 : 0;
    return ((grid[idx] >> shift) & 0xF) != 0;
}

bool RoomRegion::Contains(float rawX, float rawY, int dilateCoarse) const {
    if (!valid) return false;
    GridPoint c = ToCoarse(rawX, rawY);
    if (CoarseInRoom(c)) return true;
    for (int r = 1; r <= dilateCoarse; ++r)
        for (int dy = -r; dy <= r; ++dy)
            for (int dx = -r; dx <= r; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != r) continue;   // ring only
                if (CoarseInRoom({ c.x + dx, c.y + dy })) return true;
            }
    return false;
}

// How far (coarse cells) the player may stand from the nearest walkable cell.
static constexpr int kPlayerSnap = 5;

bool RoomRegion::Holds(float rawX, float rawY) const {
    if (!valid || cut) return false;
    const GridPoint c = ToCoarse(rawX, rawY);
    return CoarseWalkable(c) ? CoarseInRoom(c) : Contains(rawX, rawY, kPlayerSnap);
}

RoomRegion BuildRoomRegion(const uint8_t* grid, int w, int h, std::size_t sizeBytes,
                           float playerX, float playerY,
                           const std::vector<DoorSeal>& doors,
                           int gridSize, int maxSpanRaw, int sealRadiusRaw) {
    RoomRegion rg;
    if (!grid || w <= 0 || h <= 0 || sizeBytes == 0 || gridSize <= 0) return rg;
    rg.gridSize = gridSize;

    const int px = static_cast<int>(playerX), py = static_cast<int>(playerY);
    int x0 = std::max(0, px - maxSpanRaw), y0 = std::max(0, py - maxSpanRaw);
    int x1 = std::min(w, px + maxSpanRaw), y1 = std::min(h, py + maxSpanRaw);
    if (x1 <= x0 || y1 <= y0) return rg;

    // Align the crop origin to the coarse lattice so coordinates stay stable.
    x0 -= x0 % gridSize; y0 -= y0 % gridSize;
    rg.cropX = x0; rg.cropY = y0;
    rg.cw = (x1 - x0 + gridSize - 1) / gridSize;
    rg.ch = (y1 - y0 + gridSize - 1) / gridSize;
    const int cells = rg.cw * rg.ch;
    if (cells <= 0) return rg;

    // A coarse cell is walkable when at least half of its raw cells are, the radar PathFinder's
    // rule. The packed bytes are read directly: more than a million raw cells per build.
    rg.walk.assign(static_cast<size_t>(cells), 0);
    std::vector<uint16_t> walkCnt(static_cast<size_t>(rg.cw), 0);
    std::vector<uint16_t> totCnt(static_cast<size_t>(rg.cw), 0);
    for (int cy = 0; cy < rg.ch; ++cy) {
        const int ry0 = y0 + cy * gridSize, ry1 = std::min(ry0 + gridSize, y1);
        std::fill(walkCnt.begin(), walkCnt.end(), static_cast<uint16_t>(0));
        std::fill(totCnt.begin(), totCnt.end(), static_cast<uint16_t>(0));
        for (int ry = ry0; ry < ry1 && ry < h; ++ry) {
            const std::size_t rowBase = static_cast<std::size_t>(ry) * w;
            for (int rx = x0; rx < x1 && rx < w; ++rx) {
                const std::size_t idx = (rowBase + rx) >> 1;
                if (idx >= sizeBytes) break;
                const int shift = (rx & 1) ? 4 : 0;
                const int cx = (rx - x0) / gridSize;
                ++totCnt[cx];
                if (((grid[idx] >> shift) & 0xF) != 0) ++walkCnt[cx];
            }
        }
        uint8_t* rowOut = rg.walk.data() + static_cast<size_t>(cy) * rg.cw;
        for (int cx = 0; cx < rg.cw; ++cx)
            rowOut[cx] = (totCnt[cx] > 0 && walkCnt[cx] * 2 >= totCnt[cx]) ? 1 : 0;
    }

    const int sealC = std::max(1, (sealRadiusRaw + gridSize - 1) / gridSize);
    for (const auto& d : doors) {
        if (!d.closed) continue;
        GridPoint c = rg.ToCoarse(static_cast<float>(d.pos.x), static_cast<float>(d.pos.y));
        for (int dy = -sealC; dy <= sealC; ++dy)
            for (int dx = -sealC; dx <= sealC; ++dx) {
                if (dx * dx + dy * dy > sealC * sealC) continue;
                GridPoint n{ c.x + dx, c.y + dy };
                if (rg.InBounds(n)) rg.walk[static_cast<size_t>(n.y) * rg.cw + n.x] = 0;
            }
    }

    GridPoint start = rg.ToCoarse(playerX, playerY);
    if (!rg.CoarseWalkable(start)) {
        bool found = false;
        for (int r = 1; r <= kPlayerSnap && !found; ++r)
            for (int dy = -r; dy <= r && !found; ++dy)
                for (int dx = -r; dx <= r && !found; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    GridPoint n{ start.x + dx, start.y + dy };
                    if (rg.CoarseWalkable(n)) { start = n; found = true; }
                }
        if (!found) return rg;
    }

    rg.inRoom.assign(static_cast<size_t>(cells), 0);
    std::vector<int> stack;
    stack.reserve(1024);
    rg.inRoom[static_cast<size_t>(start.y) * rg.cw + start.x] = 1;
    stack.push_back(start.y * rg.cw + start.x);
    static const int OX[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
    static const int OY[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
    while (!stack.empty()) {
        const int idx = stack.back(); stack.pop_back();
        const int ux = idx % rg.cw, uy = idx / rg.cw;
        if ((ux == 0 && x0 > 0) || (uy == 0 && y0 > 0) || (ux == rg.cw - 1 && x1 < w) || (uy == rg.ch - 1 && y1 < h))
            rg.cut = true;
        for (int i = 0; i < 8; ++i) {
            const int nx = ux + OX[i], ny = uy + OY[i];
            if (static_cast<unsigned>(nx) >= static_cast<unsigned>(rg.cw) ||
                static_cast<unsigned>(ny) >= static_cast<unsigned>(rg.ch)) continue;
            const int nIdx = ny * rg.cw + nx;
            if (rg.walk[nIdx] == 0 || rg.inRoom[nIdx] != 0) continue;
            rg.inRoom[nIdx] = 1;
            stack.push_back(nIdx);
        }
    }

    rg.valid = true;
    return rg;
}

} // namespace sekhema
