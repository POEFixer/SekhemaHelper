#include "LargeMapMarkers.h"
#include "ChestTypes.h"
#include "PathArrows.h"
#include "Text.h"
#include <imgui.h>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace sekhema {

static void Marker(ImDrawList* dl, ImVec2 p, ImU32 col, float r, const char* label) {
    dl->AddCircleFilled(p, r, col);
    dl->AddCircle(p, r, IM_COL32(0, 0, 0, 180), 0, 1.5f, ImDrawFlags_StrokeCenter);
    if (label && label[0]) {
        ImVec2 ts = ImGui::CalcTextSize(label);
        ImVec2 tp(p.x - ts.x * 0.5f, p.y + r + 1.0f);
        dl->AddText(ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 200), label);
        dl->AddText(tp, IM_COL32(255, 255, 255, 235), label);
    }
}

// The look of the radar's paths: a thin line with arrows gliding along it. The arrows' phase
// is anchored to the path's END, so they do not jitter as the player moves.
static void DrawAnimatedPolyline(ImDrawList* dl, const std::vector<ImVec2>& pts,
                                 ImU32 color, float scale) {
    if (pts.size() < 2) return;

    const ImU32 lineColor = (color & 0x00FFFFFF) | 0x50000000;
    for (size_t i = 0; i + 1 < pts.size(); ++i)
        dl->AddLine(pts[i], pts[i + 1], lineColor, 1.5f);

    const auto length = [&pts](size_t i) {
        const float dx = pts[i + 1].x - pts[i].x, dy = pts[i + 1].y - pts[i].y;
        return std::sqrt(dx * dx + dy * dy);
    };
    float total = 0.0f;
    std::vector<float> ends(pts.size() - 1);   // the length up to the end of each segment
    for (size_t i = 0; i < ends.size(); ++i) ends[i] = total += length(i);
    if (!(total >= 5.0f)) return;              // too short, or not a number

    const float arrowSpacing = 45.0f * scale;
    const float arrowLen = 7.0f * scale;
    const float arrowHalfW = 3.5f * scale;
    constexpr float animSpeed = 20.0f;
    const float firstFromEnd = arrowSpacing - std::fmod(static_cast<float>(ImGui::GetTime()) * animSpeed,
                                                        arrowSpacing);

    const int arrows = ArrowCount(total, firstFromEnd, arrowSpacing);
    size_t seg = ends.size() - 1;
    for (int k = 0; k < arrows; ++k) {
        const float dist = total - (firstFromEnd + arrowSpacing * static_cast<float>(k));
        if (!(dist > 0.0f) || !SegmentAt(ends.data(), ends.size(), dist, seg)) break;
        const float segLen = length(seg);
        if (segLen <= 0.001f) continue;
        const float dx = (pts[seg + 1].x - pts[seg].x) / segLen;
        const float dy = (pts[seg + 1].y - pts[seg].y) / segLen;
        const float along = dist - (seg ? ends[seg - 1] : 0.0f);
        const ImVec2 pos(pts[seg].x + dx * along, pts[seg].y + dy * along);
        const float px = -dy, py = dx;
        const ImVec2 tip(pos.x + dx * arrowLen, pos.y + dy * arrowLen);
        const ImVec2 left(pos.x - dx * arrowLen * 0.4f + px * arrowHalfW,
                          pos.y - dy * arrowLen * 0.4f + py * arrowHalfW);
        const ImVec2 right(pos.x - dx * arrowLen * 0.4f - px * arrowHalfW,
                           pos.y - dy * arrowLen * 0.4f - py * arrowHalfW);
        dl->AddTriangleFilled(tip, left, right, color);
    }
}

static ImU32 TierLabelColor(int tier) {
    switch (tier) {
        case 1:  return IM_COL32(226, 148, 92, 255);
        case 2:  return IM_COL32(218, 218, 226, 255);
        case 3:  return IM_COL32(255, 213, 65, 255);
        default: return IM_COL32(168, 168, 168, 255);
    }
}

static void DrawOn(ImDrawList* dl, bool large, float playerZ,
                   const TrialEntities& ents, const CrystalRoute& route,
                   const Settings& s, const PluginSDK::Context* ctx) {
    const float pr = large ? s.poiRadius : s.poiRadius * 0.6f;
    const bool labels = large;

    // GridToLargeMap / GridToMiniMap take the height RELATIVE to the player: with an absolute
    // one, markers on raised platforms drift away from their place. A place that is no finite
    // number (a torn position or height) is not drawn.
    auto project = [&](float gridX, float gridY, float z, ImVec2& out) -> bool {
        float sx = 0, sy = 0;
        const bool ok = large ? ctx->Render.GridToLargeMap(gridX, gridY, z - playerZ, sx, sy)
                              : ctx->Render.GridToMiniMap(gridX, gridY, z - playerZ, sx, sy);
        if (!ok || !std::isfinite(sx) || !std::isfinite(sy)) return false;
        out = ImVec2(sx, sy);
        return true;
    };
    auto projR = [&](const RoutePoint& p, ImVec2& out) -> bool {
        return project(static_cast<float>(p.at.x), static_cast<float>(p.at.y), p.z, out);
    };
    auto projM = [&](const TrialMarker& m, ImVec2& out) -> bool {
        return project(m.gridX, m.gridY, m.worldZ, out);
    };

    if (s.showCrystals && !route.stops.empty()) {
        ImU32 col = ImGui::ColorConvertFloat4ToU32(s.crystalColor);
        // A point that does not project splits the path into runs.
        std::vector<ImVec2> run;
        run.reserve(route.polyline.size());
        const float arrowScale = large ? 1.0f : 0.6f;
        for (size_t i = 0; i < route.polyline.size(); ++i) {
            ImVec2 sp;
            if (projR(route.polyline[i], sp)) {
                run.push_back(sp);
            } else if (!run.empty()) {
                DrawAnimatedPolyline(dl, run, col, arrowScale);
                run.clear();
            }
        }
        if (!run.empty()) DrawAnimatedPolyline(dl, run, col, arrowScale);
        for (size_t i = 0; i < route.stops.size(); ++i) {
            ImVec2 sp;
            if (projR(route.stops[i], sp)) {
                char num[8]; std::snprintf(num, sizeof(num), "%zu", i + 1);
                Marker(dl, sp, col, pr, num);
            }
        }
        if (route.hasDoor) {
            ImVec2 dp;
            if (projR(route.doorPoint, dp)) {
                const float r = pr * 1.1f;
                const ImVec2 pts[4] = { {dp.x, dp.y - r}, {dp.x + r, dp.y},
                                        {dp.x, dp.y + r}, {dp.x - r, dp.y} };
                dl->AddConvexPolyFilled(pts, 4, col);
                dl->AddPolyline(pts, 4, IM_COL32(0, 0, 0, 180), 1.5f, ImDrawFlags_Closed);
                if (labels) {
                    const char* exitLabel = I18n::Tr("map_exit");
                    ImVec2 ts = ImGui::CalcTextSize(exitLabel);
                    ImVec2 tp(dp.x - ts.x * 0.5f, dp.y + r + 1.0f);
                    dl->AddText(ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 200), exitLabel);
                    dl->AddText(tp, IM_COL32(255, 255, 255, 235), exitLabel);
                }
            }
        }
    }

    // Chests in three passes, circles, labels, rings: chests stand close together, and a ring
    // must stay visible over its neighbours.
    if (s.showChests && !ents.chests.empty()) {
        const float cr = large ? s.chestRadius : s.chestRadius * 0.6f;

        auto typeOf = [&](const std::string& id) -> const ChestTypeSetting* {
            for (const auto& t : s.chestTypes) if (t.id == id) return &t;
            return nullptr;
        };

        struct Drawn { ImVec2 p; const TrialMarker* m; const ChestTypeSetting* t; bool ring; };
        std::vector<Drawn> drawn;
        drawn.reserve(ents.chests.size());

        for (const auto& c : ents.chests) {
            const ChestTypeSetting* t = typeOf(c.label);
            if (t && !t->show) continue;
            ImVec2 sp;
            if (!projM(c, sp)) continue;
            drawn.push_back({sp, &c, t, t && t->highlight});
        }

        for (const auto& d : drawn) {
            ImU32 col = d.t ? ImGui::ColorConvertFloat4ToU32(d.t->color)
                            : IM_COL32(190, 190, 190, 255);
            dl->AddCircleFilled(d.p, cr, col);
            dl->AddCircle(d.p, cr, IM_COL32(0, 0, 0, 180), 0, 1.2f, ImDrawFlags_StrokeCenter);
        }
        if (labels && s.showChestLabels) {
            for (const auto& d : drawn) {
                const ChestTypeInfo* info = FindChestTypeInfo(d.m->label);
                const std::string text = ChestLabel(d.m->label, info ? info->mapLabel : d.m->label) +
                    (d.m->quality == 2 ? "+" : d.m->quality == 3 ? "++" : "");
                ImVec2 ts = ImGui::CalcTextSize(text.c_str());
                ImVec2 tp(d.p.x - ts.x * 0.5f, d.p.y + cr + 1.0f);
                dl->AddText(ImVec2(tp.x + 1, tp.y + 1), IM_COL32(0, 0, 0, 210), text.c_str());
                dl->AddText(tp, TierLabelColor(d.m->chestTier), text.c_str());
            }
        }
        for (const auto& d : drawn)
            if (d.ring) dl->AddCircle(d.p, cr + 2.5f, IM_COL32(255, 255, 255, 235), 0, 2.2f, ImDrawFlags_StrokeCenter);
    }

    if (s.showPortals)
        for (const auto& m : ents.portals) {
            ImVec2 sp;
            if (projM(m, sp)) Marker(dl, sp, ImGui::ColorConvertFloat4ToU32(s.portalColor),
                                     pr, labels ? I18n::Tr("map_portal") : nullptr);
        }
    if (s.showLevers)
        for (const auto& m : ents.levers) {
            ImVec2 sp;
            if (projM(m, sp)) Marker(dl, sp, ImGui::ColorConvertFloat4ToU32(s.leverColor),
                                     pr, labels ? I18n::Tr("map_lever") : nullptr);
        }
}

void DrawLargeMapMarkers(const TrialEntities& ents, const CrystalRoute& route,
                         const Settings& s, const PluginSDK::Context* ctx) {
    if (!ctx) return;
    const bool large = ctx->Render.GetLargeMapTransform().IsVisible;
    const bool mini  = ctx->Render.GetMiniMapTransform().IsVisible;
    if (!large && !mini) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();   // over the game, under every window
    const float playerZ = ctx->Entities.GetPlayer().TerrainHeight;
    if (large) DrawOn(dl, true,  playerZ, ents, route, s, ctx);
    if (mini)  DrawOn(dl, false, playerZ, ents, route, s, ctx);
}

} // namespace sekhema
