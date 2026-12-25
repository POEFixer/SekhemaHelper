#include "MapOverlay.h"
#include "Theme.h"
#include <imgui.h>

namespace sekhema {

bool LayersMatchFloor(const PluginSDK::Context* ctx, uintptr_t layersC, const SekhemaFloor& floor,
                      std::vector<uintptr_t>* layers) {
    if (!ctx || !layersC) return false;
    const int layerCount = static_cast<int>(floor.layers.size());
    if (layerCount <= 0 || ctx->Ui.Read(layersC).ChildCount < layerCount) return false;
    bool branched = false;
    for (int li = 0; li < layerCount; ++li) {
        const uintptr_t layerC = ctx->Ui.GetChildAt(layersC, li);
        const int rooms = static_cast<int>(floor.layers[static_cast<size_t>(li)].size());
        if (!layerC || ctx->Ui.Read(layerC).ChildCount < rooms) return false;
        branched = branched || rooms >= 2;
        if (layers) layers->push_back(layerC);
    }
    return branched;
}

void DrawMapOverlay(const SekhemaFloor& floor, const Settings& s,
                    const PluginSDK::Context* ctx, uintptr_t panel) {
    if (!ctx || !panel || !floor.structurePresent) return;

    // Closing the map clears only the panel's own visibility bit: the room widgets keep theirs
    // and their rectangles, so without this check the marks would stand over the terrain.
    if (!ctx->Ui.IsVisible(panel)) return;

    // The container of the room widgets, child[layer].child[room]: a fixed path measured on
    // PoE2 0.5, so it must have the floor's shape or nothing is drawn.
    static const int kLayersPath[] = {0, 0, 1};
    uintptr_t layersC = ctx->Ui.FollowPath(panel, kLayersPath, 3);
    std::vector<uintptr_t> layers;
    if (!LayersMatchFloor(ctx, layersC, floor, &layers)) return;

    // The rooms that get a mark; one call places all their widgets, which share their parents.
    struct Mark { const SekhemaRoom* room; bool frame; };
    std::vector<Mark> marks;
    std::vector<uintptr_t> widgets;
    for (int li = 0; li < static_cast<int>(floor.layers.size()); ++li) {
        const auto& rooms = floor.layers[li];
        for (int ri = 0; ri < static_cast<int>(rooms.size()); ++ri) {
            const SekhemaRoom& room = rooms[ri];
            const bool isCurrent = (li == floor.playerLayer && ri == floor.playerRoom);
            const bool frame = s.drawBestPath && room.onBestPath && !isCurrent;
            if (!frame && room.affliction.empty()) continue;
            const uintptr_t widget = ctx->Ui.GetChildAt(layers[li], ri);
            if (!widget) continue;
            marks.push_back({ &room, frame });
            widgets.push_back(widget);
        }
    }
    if (marks.empty()) return;

    const Theme th = MakeTheme();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImU32 pathCol = ImGui::ColorConvertFloat4ToU32(s.bestPathColor);
    const auto rects = ctx->Ui.ComputeScreenRects(widgets);
    for (size_t i = 0; i < marks.size(); ++i) {
        const auto& r = rects[i];
        if (!r.ok || r.w <= 0.0f || r.h <= 0.0f) continue;

        if (!marks[i].room->affliction.empty()) {
            const ImVec2 c(r.x + 9.0f, r.y + 9.0f);
            dl->AddCircleFilled(c, 5.5f, RiskColor(th, marks[i].room->risk));
            dl->AddCircle(c, 5.5f, IM_COL32(0, 0, 0, 170), 0, 1.5f, ImDrawFlags_StrokeCenter);
        }
        if (marks[i].frame)
            dl->AddRect(ImVec2(r.x, r.y), ImVec2(r.x + r.w, r.y + r.h), pathCol, 8.0f, s.frameThickness,
                        ImDrawFlags_StrokeCenter);
    }
}

} // namespace sekhema
