#include "DashboardUI.h"
#include "Theme.h"
#include "Text.h"
#include "../../../POEFixer/plugin_sdk/PluginInfoWindow.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace sekhema {

static void DrawResources(const Theme& th, const SekhemaResources& res) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::TextUnformatted(I18n::Tr("dashboard_honour"));
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float h = ImGui::GetTextLineHeight() * 1.1f;
    float pct = res.valid ? std::clamp(res.honourPct, 0.0f, 100.0f) : 0.0f;
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), th.surfaceAlt, 4.0f);
    dl->AddRectFilled(p, ImVec2(p.x + w * (pct / 100.0f), p.y + h), HonourColor(pct), 4.0f);
    char buf[64];
    if (res.honourMax > 0)
        std::snprintf(buf, sizeof(buf), "%d / %d   %.0f%%", res.honourCurrent, res.honourMax, pct);
    else
        std::snprintf(buf, sizeof(buf), "%.0f%%", pct);
    ImVec2 ts = ImGui::CalcTextSize(buf);
    dl->AddText(ImVec2(p.x + (w - ts.x) * 0.5f, p.y + (h - ts.y) * 0.5f), th.text, buf);
    ImGui::Dummy(ImVec2(w, h));
    Show(I18n::TrF("dashboard_water", { { "count", Num("%d", res.sacredWater) } }));
    ImGui::SameLine(0, ImGui::GetFontSize() * 1.5f);
    Show(I18n::TrF("dashboard_keys", { { "bronze", Num("%d", res.keysBronze) },
        { "silver", Num("%d", res.keysSilver) }, { "gold", Num("%d", res.keysGold) } }));
    ImGui::Separator();
}

static void TextCol(ImU32 colour, const std::string& text) {
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopStyleColor();
}

// The distance between the lines of a row and of its tooltip: less than between two rows.
static ImVec2 LineSpacing() { return ImVec2(ImGui::GetStyle().ItemSpacing.x, 4.0f); }

// A text with its number at `right`; `risk`: with the mark of the trial map before it. The line
// asks for the width of both and `margin` beside them, so they never meet.
static void DrawValueLine(const Theme& th, const std::string& text, ImU32 textCol, const std::string& value,
                          ImU32 valueCol, float right, float margin, const Risk* risk = nullptr) {
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float lineH = ImGui::GetTextLineHeight();
    if (risk) {
        const float r = std::floor(lineH * 0.28f) + 0.5f;
        const ImVec2 c(at.x + r, at.y + std::floor(lineH * 0.5f) + 1.0f);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddCircleFilled(c, r, RiskColor(th, *risk));
        dl->AddCircle(c, r, IM_COL32(0, 0, 0, 170), 0, 1.5f, ImDrawFlags_StrokeCenter);
        ImGui::Dummy(ImVec2(r * 2.0f, lineH));
        ImGui::SameLine(0.0f, lineH * 0.35f);
    }
    TextCol(textCol, text);
    const float valueW = ImGui::CalcTextSize(value.c_str()).x;
    ImGui::SameLine(0.0f, lineH);
    ImGui::Dummy(ImVec2(valueW + margin, lineH));
    ImGui::PushStyleColor(ImGuiCol_Text, valueCol);
    ImGui::RenderText(ImVec2(right - valueW, at.y), value.c_str());
    ImGui::PopStyleColor();
}

static std::string RoomTitle(const SekhemaRoom& room) {
    return room.roomType.empty() ? std::string(I18n::Tr("dashboard_room")) : RoomTypeName(room.roomType);
}

// What the way through this door is worth: its room, the rooms behind it, and their sum.
static void DrawChoiceTooltip(const Theme& th, const SekhemaFloor& floor, const SekhemaRoom& room) {
    // Readable, and told from the lines it explains.
    const ImU32 note = MixU32(ImGui::ColorConvertU32ToFloat4(th.textDim), ImGui::ColorConvertU32ToFloat4(th.text), 0.5f);
    ImGui::BeginTooltip();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, LineSpacing());
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetFontSize() * 24.0f);
    // The sum of the rounded numbers, so that the lines add up to it.
    long total = 0;
    bool known = true;
    const auto line = [&](const std::string& text, double weight, ImU32 valueCol, const AfflictionCost* cost, const Risk* risk) {
        DrawValueLine(th, text, th.text, WeightText(weight, !cost || cost->known), valueCol, right, 0.0f, risk);
        total += std::lround(weight);
        if (cost && !cost->known) known = false;
    };

    if (!room.Revealed()) line(I18n::Tr("dashboard_not_revealed"), 0.0, th.text, nullptr, nullptr);
    if (!room.roomType.empty()) line(RoomTypeName(room.roomType), room.typeWeight, th.text, nullptr, nullptr);
    if (!room.reward.empty()) {
        line(RewardName(room.reward), room.rewardWeight, th.text, nullptr, nullptr);
        if (room.rewardPenalty != 0.0) {
            const std::string number = WeightText(room.rewardWeight - room.rewardPenalty);
            const std::string penalty = WeightText(room.rewardPenalty), sum = WeightText(room.rewardWeight);
            TextCol(note, room.reward == "Merchant"
                ? I18n::TrF("dashboard_tip_water", { { "number", number }, { "penalty", penalty }, { "total", sum } })
                : I18n::TrF("dashboard_tip_honour", { { "number", number }, { "penalty", penalty }, { "total", sum } }));
        }
    }
    if (!room.affliction.empty()) {
        const AfflictionCost& cost = room.afflictionCost;
        line(AfflictionName(room.affliction), cost.weight, RiskColor(th, room.risk), &cost, &room.risk);
        if (cost.isComputed)
            TextCol(note, I18n::TrF("tooltip_weight_sum", { { "computed", WeightText(cost.computed, cost.known) },
                { "number", WeightText(cost.weight - cost.computed) }, { "total", WeightText(cost.weight, cost.known) } }));
        else if (cost.cancelled)
            TextCol(note, I18n::Tr("profiles_auto_queen"));
    }

    // The rooms behind it on the way the number stands for; rooms not revealed in a row are one line.
    int hidden = 0;
    const auto endHidden = [&] {
        if (hidden > 0) line(I18n::TrF("dashboard_tip_hidden", { { "count", Num("%d", hidden) } }), 0.0, th.text, nullptr, nullptr);
        hidden = 0;
    };
    int next = room.nextOnPath;
    if (next >= 0) {
        ImGui::Separator();
        TextCol(note, I18n::Tr("dashboard_tip_behind"));
    }
    for (size_t l = static_cast<size_t>(floor.playerLayer + 2); next >= 0 && l < floor.layers.size(); ++l) {
        const SekhemaRoom& behind = floor.layers[l][static_cast<size_t>(next)];
        next = behind.nextOnPath;
        if (!behind.Revealed()) { ++hidden; continue; }
        endHidden();
        std::string text = RoomTitle(behind);
        if (!behind.reward.empty()) text += ", " + RewardName(behind.reward);
        const bool cursed = !behind.affliction.empty();
        if (cursed) text += ", " + AfflictionName(behind.affliction);
        line(text, behind.score - kRoomScoreBase, th.text, &behind.afflictionCost, cursed ? &behind.risk : nullptr);
    }
    endHidden();

    ImGui::Separator();
    DrawValueLine(th, I18n::Tr("dashboard_tip_total"), th.text, WeightText(static_cast<double>(total), known), th.text, right, 0.0f);
    TextCol(note, I18n::Tr("dashboard_tip_scale"));
    if (!known) TextCol(note, I18n::Tr("dashboard_tip_unknown"));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleVar();
    ImGui::EndTooltip();
}

static void DrawChoiceRow(const Theme& th, const SekhemaFloor& floor, const SekhemaRoom& room, float displayScore) {
    ImGui::PushID(&room);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const bool best = room.onBestPath;
    const float pad = best ? 6.0f : 2.0f;   // above and below
    const float margin = 10.0f;             // beside the numbers
    ImVec2 p0 = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    const float right = p0.x + w - margin;

    // The content goes to channel 1, so the highlight can be drawn behind it (channel 0) once
    // its height is known.
    dl->ChannelsSplit(2);
    dl->ChannelsSetCurrent(1);
    ImGui::SetCursorScreenPos(ImVec2(p0.x + 8.0f, p0.y + pad));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, LineSpacing());
    ImGui::BeginGroup();
    {
        const ImU32 detailCol = best ? th.text : th.textDim;
        // Lighter on the highlight, where the plain colours are hard to read.
        const ImVec4 riskCol = ImGui::ColorConvertU32ToFloat4(RiskColor(th, room.risk));
        const ImU32 weightCol = MixU32(riskCol, ImVec4(1.0f, 1.0f, 1.0f, 1.0f), best ? 0.45f : 0.0f);
        DrawValueLine(th, (best ? ">> " : "") + RoomTitle(room), best ? th.accent : th.text,
                      Num("%.1f", displayScore), best ? th.accent : th.textDim, right, margin);
        if (!room.Revealed()) TextCol(detailCol, I18n::Tr("dashboard_not_revealed"));
        if (!room.reward.empty()) TextCol(detailCol, RewardName(room.reward));
        if (!room.affliction.empty())
            DrawValueLine(th, AfflictionName(room.affliction), th.text,
                          WeightText(room.afflictionCost.weight, room.afflictionCost.known), weightCol,
                          right, margin, &room.risk);
    }
    ImGui::EndGroup();
    ImGui::PopStyleVar();
    float contentBottom = ImGui::GetItemRectMax().y;

    dl->ChannelsSetCurrent(0);
    const ImVec2 r1(p0.x + w, contentBottom + pad);
    if (best) {
        dl->AddRectFilled(p0, r1, th.accentDim, 6.0f);
        dl->AddRect(p0, r1, th.accent, 6.0f, 2.0f, ImDrawFlags_StrokeCenter);
    }
    dl->ChannelsMerge();
    // An item of its own, so that the tooltip waits until the mouse rests on this row and then stays
    // while it is on it. Slow steps at a high frame rate count as rest, hence the delay per row.
    ImGui::ItemAdd(ImRect(p0, r1), 0);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_Stationary | ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay))
        DrawChoiceTooltip(th, floor, room);

    ImGui::SetCursorScreenPos(ImVec2(p0.x, contentBottom + pad + 6.0f));
    ImGui::PopID();
}

static void DrawRoute(const Theme& th, const SekhemaFloor& floor) {
    ImGui::TextUnformatted(I18n::Tr("dashboard_route"));
    std::string strip;
    int remaining = 0;
    for (size_t L = 0; L < floor.layers.size(); ++L) {
        bool isPlayer = ((int)L == floor.playerLayer);
        const SekhemaRoom* onPath = nullptr;
        for (const auto& r : floor.layers[L]) if (r.onBestPath) { onPath = &r; break; }
        if (!onPath) continue;
        const char* glyph = isPlayer ? "[#]" : (onPath->roomType == "Boss" ? "*" : "[ ]");
        if (!strip.empty()) strip += " > ";
        strip += glyph;
        if ((int)L > floor.playerLayer) ++remaining;
    }
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(th.text), "%s", strip.c_str());
    ImGui::SameLine(0.0f, ImGui::GetFontSize());
    const std::string left = I18n::TrF("dashboard_rooms_left", { { "count", Num("%d", remaining) } });
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(th.textDim), "%s", left.c_str());
}

void DrawDashboard(const PluginSDK::OverlayService& overlay, const SekhemaFloor& floor,
                   const SekhemaResources& res, Settings& settings) {
    if (!settings.dashboardVisible) return;
    Theme th = MakeTheme();

    // The host places the window, remembers its place in and out of the game and draws its gear
    // menu. The title-bar X and the menu's Close clear dashboardVisible.
    PluginSDK::InfoWindowOptions o;
    o.id = "dashboard";
    o.title = "SekhemaHelper";
    o.flags = ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize;
    o.defaultPos = ImVec2(40.0f, 120.0f);
    o.legacyPos = settings.dashboardPos;

    ImGui::SetNextWindowSize(ImVec2(340, 0), ImGuiCond_FirstUseEver);   // auto-resized window
    PluginSDK::InfoWindow window(overlay, o, &settings.dashboardVisible);
    if (window) {
        if (res.valid) DrawResources(th, res);

        if (!floor.structurePresent) {
            // In a Sanctum_N zone (the caller gates on that) whose floor has not resolved yet.
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(th.textDim), "%s", I18n::Tr("dashboard_resolving"));
        } else if (!floor.valid) {
            // Every room is hidden (Model.h structurePresent).
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(th.textDim), "%s", I18n::Tr("dashboard_rooms_hidden"));
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(th.textDim), "%s", I18n::Tr("dashboard_rooms_hidden_hint"));
        } else {
            ImGui::TextUnformatted(I18n::Tr("dashboard_next_room"));
            auto choices = floor.Choices();
            // Shown is the path value to the boss, scaled to 0..10 among the choices, so the
            // highlighted room has the highest number; not the room's own score.
            double lo = 1e300, hi = -1e300;
            for (auto* c : choices) {
                if (c->pathScore < lo) lo = c->pathScore;
                if (c->pathScore > hi) hi = c->pathScore;
            }
            double span = hi - lo;
            std::sort(choices.begin(), choices.end(),
                      [](const SekhemaRoom* a, const SekhemaRoom* b){
                          if (a->onBestPath != b->onBestPath) return a->onBestPath;
                          return a->pathScore > b->pathScore; });
            for (auto* c : choices) {
                float ds = (span > 1e-9) ? static_cast<float>(10.0 * (c->pathScore - lo) / span) : 10.0f;
                DrawChoiceRow(th, floor, *c, ds);
            }

            ImGui::Separator();
            DrawRoute(th, floor);
        }
    }
}   // the window ends here

} // namespace sekhema
