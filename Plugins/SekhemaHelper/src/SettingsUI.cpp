#include "SettingsUI.h"
#include "AfflictionCatalog.h"
#include "WeightCalculator.h"
#include "Text.h"
#include "../../../POEFixer/plugin_sdk/PluginUi.h"
#include <imgui.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace sekhema {

static char s_search[64] = {};

// Puts the next item, `width` pixels wide, on the current line `gap` pixels after the
// last item when it still fits there; otherwise it starts the next line. A translated
// label is often wider than the English one, so a fixed SameLine would push the item
// past the window's right edge.
static void SameLineIfFits(float gap, float width) {
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::GetItemRectMax().x + gap + width <= right) ImGui::SameLine(0.0f, gap);
}

static float CheckboxWidth(const char* label) {
    return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(label).x;
}

// The width of a checkbox with its label followed by a colour button (ColorEdit4 with
// ImGuiColorEditFlags_NoInputs) on the same line.
static float CheckboxWithColorWidth(const char* label) {
    return CheckboxWidth(label) + ImGui::GetStyle().ItemSpacing.x + ImGui::GetFrameHeight();
}

// Case folding for the search box: ASCII and Cyrillic (the names are shown in the
// program language). Anything else is compared as it is.
static std::string FoldCase(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) { out.push_back(static_cast<char>(std::tolower(c))); continue; }
        if (c == 0xD0 && i + 1 < text.size()) {
            const unsigned char d = static_cast<unsigned char>(text[i + 1]);
            if (d >= 0x90 && d <= 0x9F) {          // U+0410..U+041F -> U+0430..U+043F
                out.push_back(static_cast<char>(0xD0)); out.push_back(static_cast<char>(d + 0x20)); ++i; continue;
            }
            if (d >= 0xA0 && d <= 0xAF) {          // U+0420..U+042F -> U+0440..U+044F
                out.push_back(static_cast<char>(0xD1)); out.push_back(static_cast<char>(d - 0x20)); ++i; continue;
            }
            if (d >= 0x80 && d <= 0x8F) {          // U+0400..U+040F -> U+0450..U+045F
                out.push_back(static_cast<char>(0xD1)); out.push_back(static_cast<char>(d + 0x10)); ++i; continue;
            }
        }
        out.push_back(static_cast<char>(c));
    }
    return out;
}

using WeightMap = std::map<std::string, float>;
using NameOf = std::string (*)(const std::string&);

// One drawn weight row: its text in the program language and its (English-keyed) entry.
struct WeightRow {
    std::string text;
    WeightMap::iterator entry;
};

// The rows of one weight group, sorted by their text; `filter` applies the search box
// (to the text and to the English name).
static std::vector<WeightRow> SortedRows(WeightMap& dict, NameOf nameOf, bool filter) {
    const std::string needle = filter ? FoldCase(s_search) : std::string();
    std::vector<WeightRow> rows;
    rows.reserve(dict.size());
    for (auto it = dict.begin(); it != dict.end(); ++it) {
        std::string text = nameOf(it->first);
        if (!needle.empty() && FoldCase(text).find(needle) == std::string::npos &&
            FoldCase(it->first).find(needle) == std::string::npos)
            continue;
        rows.push_back({ std::move(text), it });
    }
    std::sort(rows.begin(), rows.end(), [](const WeightRow& a, const WeightRow& b) { return a.text < b.text; });
    return rows;
}

static float NumberFieldWidth() { return ImGui::GetFontSize() * 4.5f; }

// The space before the name in an affliction row: the number and the icon.
static constexpr float kIconGap = 5.0f;
static float AfflictionNameOffset() {
    return NumberFieldWidth() + ImGui::GetStyle().ItemSpacing.x + ImGui::GetFrameHeight() + kIconGap;
}

static void DrawWeightColumn(const char* id, const char* title, WeightMap& dict, NameOf nameOf,
                             float width, float height) {
    ImGui::BeginChild(id, ImVec2(width, height), true);
    ImGui::TextUnformatted(title);
    ImGui::Separator();
    ImGui::PushID(id);
    for (auto& row : SortedRows(dict, nameOf, false)) {
        ImGui::PushID(row.entry->first.c_str());
        ImGui::SetNextItemWidth(NumberFieldWidth());
        ImGui::DragFloat("##w", &row.entry->second, 25.0f, -kMaxWeight, kMaxWeight, "%.0f",
                         ImGuiSliderFlags_AlwaysClamp);
        ImGui::SameLine();
        ImGui::TextUnformatted(row.text.c_str());
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", row.text.c_str());
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::EndChild();
}

// The computed weight and its explanation, told from what the user can set.
static constexpr ImVec4 kComputed(0.45f, 0.75f, 1.0f, 1.0f);

static std::string WeightText(double weight) { return Num("%ld", std::lround(weight)); }

// A computed weight with a question mark when a defence behind it is not known.
static std::string ComputedText(const DefenceWeight& computed) {
    if (computed.known) return WeightText(computed.weight);
    return computed.weight < 0.0 ? WeightText(computed.weight) + " ?" : std::string("?");
}

// What stands beside the name of a curse whose weight is not the number of its row; "" otherwise.
static std::string WeightNote(const std::string& name, const PlayerDefenses* defenses) {
    if (IsCancelledByQueenOfTheForest(name)) {
        if (!defenses) return {};
        if (!defenses->queenKnown) return I18n::Tr("profiles_auto_queen_unknown");
        return defenses->hasQueenOfTheForest ? I18n::Tr("profiles_auto_queen") : "";
    }
    const auto computed = WeightFromDefences(name, defenses ? *defenses : PlayerDefenses{});
    if (!computed) return {};
    if (!defenses) return I18n::Tr("profiles_auto_no_trial");
    return I18n::TrF("profiles_auto", { { "weight", ComputedText(*computed) } });
}

// The widest text of a list: its names, and the notes that can stand under them.
static float WidestText(const WeightMap& dict, NameOf nameOf) {
    float width = 0.0f;
    for (const auto& kv : dict) width = (std::max)(width, ImGui::CalcTextSize(nameOf(kv.first).c_str()).x);
    return width;
}
static float WidestNote(const WeightMap& dict, const PlayerDefenses* defenses) {
    float width = 0.0f;
    for (const auto& kv : dict) width = (std::max)(width, ImGui::CalcTextSize(WeightNote(kv.first, defenses).c_str()).x);
    return width;
}

// The width of a list that cuts nothing. The search box does not change it.
static float ListWidth(const char* title, float rowWidth) {
    const ImGuiStyle& style = ImGui::GetStyle();
    return std::ceil((std::max)(ImGui::CalcTextSize(title).x, rowWidth)) + style.WindowPadding.x * 2.0f + style.ScrollbarSize;
}

// How the number of the row and the computed weight make up the curse's weight.
static void WeightRule(const std::string& name, float number, const PlayerDefenses* defenses) {
    if (IsCancelledByQueenOfTheForest(name)) {
        ImGui::Spacing();
        ImGui::TextColored(kComputed, "%s", I18n::Tr("tooltip_worn_sandals"));
        if (defenses && !defenses->queenKnown) ImGui::TextUnformatted(I18n::Tr("tooltip_queen_unknown"));
        return;
    }
    const auto computed = WeightFromDefences(name, defenses ? *defenses : PlayerDefenses{});
    if (!computed) return;
    ImGui::Spacing();
    ImGui::TextColored(kComputed, "%s", I18n::Tr("tooltip_build_aware"));
    if (!defenses) {
        ImGui::TextUnformatted(I18n::Tr("tooltip_weight_no_trial"));
        return;
    }
    Show(I18n::TrF("tooltip_weight_sum", { { "computed", ComputedText(*computed) },
        { "number", WeightText(number) }, { "total", WeightText(number + computed->weight) } }));
    // Only the values of this curse: a "?" at another one would say nothing about its weight.
    const auto value = [](int v, bool known) { return known ? Num("%d", v) : std::string("?"); };
    const std::string armour = value(defenses->armour, defenses->armourKnown);
    const std::string evasion = value(defenses->evasion, defenses->evasionKnown);
    const std::string energyShield = value(defenses->energyShield, defenses->vitalsKnown);
    const std::string life = value(defenses->life, defenses->vitalsKnown);
    if (!computed->fromEnergyShieldLife)
        Show(I18n::TrF("tooltip_defences_armour_evasion", { { "armour", armour }, { "evasion", evasion } }));
    else if (!computed->fromArmourEvasion)
        Show(I18n::TrF("tooltip_defences_energy_shield_life", { { "energy_shield", energyShield }, { "life", life } }));
    else
        Show(I18n::TrF("tooltip_defences_all", { { "armour", armour }, { "evasion", evasion },
                                                 { "energy_shield", energyShield }, { "life", life } }));
    if (!computed->known) ImGui::TextUnformatted(I18n::Tr("tooltip_defence_unknown"));
}

static void AfflictionTooltip(const AfflictionInfo& info, AfflictionIcons* icons, float number,
                              const PlayerDefenses* defenses) {
    ImGui::BeginTooltip();
    ImTextureID tex = icons ? icons->Get(info.iconFile) : ImTextureID{};
    if (tex) {
        ImGui::Image(tex, ImVec2(48.0f, 48.0f));
        ImGui::SameLine();
    }
    ImGui::BeginGroup();
    ImGui::TextUnformatted(AfflictionName(info.name).c_str());
    if (info.major)
        ImGui::TextColored(ImVec4(0.95f, 0.35f, 0.35f, 1.0f), "%s", I18n::Tr("tooltip_major_affliction"));
    else
        ImGui::TextColored(ImVec4(0.95f, 0.75f, 0.30f, 1.0f), "%s", I18n::Tr("tooltip_minor_affliction"));
    ImGui::EndGroup();
    ImGui::Separator();
    ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + ImGui::GetFontSize() * 24.0f);
    ImGui::TextUnformatted(AfflictionDescription(info).c_str());
    WeightRule(info.name, number, defenses);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}

// A row whose icon file is missing keeps an empty place for it.
static void DrawAfflictionColumn(const char* id, const char* title, WeightMap& dict, AfflictionIcons* icons,
                                 const PlayerDefenses* defenses, float width, float height) {
    ImGui::BeginChild(id, ImVec2(width, height), true);
    ImGui::TextUnformatted(title);
    ImGui::Separator();
    ImGui::PushID(id);
    const float iconSz = ImGui::GetFrameHeight();
    for (auto& row : SortedRows(dict, &AfflictionName, true)) {
        const std::string& name = row.entry->first;
        const AfflictionInfo* info = FindAffliction(name.c_str());
        ImGui::PushID(name.c_str());
        const float rowX = ImGui::GetCursorPosX();
        ImGui::SetNextItemWidth(NumberFieldWidth());
        ImGui::DragFloat("##w", &row.entry->second, 25.0f, -kMaxWeight, kMaxWeight, "%.0f",
                         ImGuiSliderFlags_AlwaysClamp);
        const bool hasRule = IsCancelledByQueenOfTheForest(name) || WeightFromDefences(name, PlayerDefenses{});
        bool hovered = hasRule && ImGui::IsItemHovered() && !ImGui::IsItemActive();
        ImGui::SameLine();
        ImTextureID tex = (icons && info) ? icons->Get(info->iconFile) : ImTextureID{};
        if (tex) ImGui::Image(tex, ImVec2(iconSz, iconSz));
        else     ImGui::Dummy(ImVec2(iconSz, iconSz));
        hovered = hovered || ImGui::IsItemHovered();
        ImGui::SameLine(0.0f, kIconGap);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(row.text.c_str());
        hovered = hovered || ImGui::IsItemHovered();
        if (const std::string note = WeightNote(name, defenses); !note.empty()) {
            const ImGuiStyle& style = ImGui::GetStyle();
            SameLineIfFits(style.ItemSpacing.x, ImGui::CalcTextSize(note.c_str()).x);
            // On a line of its own it stands under the name.
            ImGui::SetCursorPosX((std::max)(ImGui::GetCursorPosX(), rowX + AfflictionNameOffset()));
            ImGui::TextColored(kComputed, "%s", note.c_str());
            hovered = hovered || ImGui::IsItemHovered();
        }
        if (hovered) {
            if (info) AfflictionTooltip(*info, icons, row.entry->second, defenses);
            else      ImGui::SetTooltip("%s", row.text.c_str());
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    ImGui::EndChild();
}

static void DrawProfilesTab(Settings& s, AfflictionIcons* icons, const PlayerDefenses* defenses) {
    if (ImGui::BeginCombo(I18n::TrId("profiles_profile"), ProfileName(s.activeProfileName).c_str())) {
        for (auto& p : s.profiles) {
            const std::string label = ProfileName(p.name) + "###" + p.name;
            if (ImGui::Selectable(label.c_str(), p.name == s.activeProfileName))
                s.activeProfileName = p.name;
        }
        ImGui::EndCombo();
    }
    WeightProfile* prof = s.ActiveProfile();
    if (!prof) { ImGui::TextDisabled("%s", I18n::Tr("profiles_none")); return; }
    const ImGuiStyle& style = ImGui::GetStyle();
    SameLineIfFits(style.ItemSpacing.x,
                   ImGui::CalcTextSize(I18n::Tr("profiles_reset")).x + style.FramePadding.x * 2.0f);
    if (ImGui::Button(I18n::TrId("profiles_reset"))) {
        for (auto& def : DefaultProfiles())
            if (def.name == prof->name) { *prof = def; MergeProfileDefaults(*prof); break; }
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14.0f);
    ImGui::InputTextWithHint("##search", I18n::Tr("profiles_search_hint"), s_search, sizeof(s_search));
    // Side by side while every list keeps the width of its names, else the afflictions above the
    // other two, else one above the other.
    const float spacing = style.ItemSpacing.x;
    const float avail = ImGui::GetContentRegionAvail().x;
    const float nameOffset = NumberFieldWidth() + spacing;
    float afflictionsW = ListWidth(I18n::Tr("profiles_afflictions"), AfflictionNameOffset() +
        (std::max)(WidestText(prof->afflictionWeights, &AfflictionName), WidestNote(prof->afflictionWeights, defenses)));
    float roomTypesW = ListWidth(I18n::Tr("profiles_room_types"), nameOffset + WidestText(prof->roomTypeWeights, &RoomTypeName));
    float rewardsW = ListWidth(I18n::Tr("profiles_rewards"), nameOffset + WidestText(prof->rewardWeights, &RewardName));
    const float spare = avail - afflictionsW - roomTypesW - rewardsW - spacing * 2.0f;
    const float spareOfTwo = avail - roomTypesW - rewardsW - spacing;
    if (spare >= 0.0f) {
        afflictionsW += spare / 3.0f; roomTypesW += spare / 3.0f; rewardsW += spare / 3.0f;
    } else if (spareOfTwo >= 0.0f) {
        afflictionsW = avail; roomTypesW += spareOfTwo / 2.0f; rewardsW += spareOfTwo / 2.0f;
    } else {
        afflictionsW = roomTypesW = rewardsW = avail;
    }
    const float colH = 320.0f;
    DrawAfflictionColumn("##afflictions", I18n::Tr("profiles_afflictions"), prof->afflictionWeights, icons, defenses, afflictionsW, colH);
    if (spare >= 0.0f) ImGui::SameLine();
    DrawWeightColumn("##room_types", I18n::Tr("profiles_room_types"), prof->roomTypeWeights, &RoomTypeName, roomTypesW, colH);
    if (spareOfTwo >= 0.0f) ImGui::SameLine();
    DrawWeightColumn("##rewards", I18n::Tr("profiles_rewards"), prof->rewardWeights, &RewardName, rewardsW, colH);
    ImGui::Separator();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.5f);
    ImGui::DragFloat(I18n::TrId("profiles_avoid_merchant"), &prof->avoidMerchantBelowWater,
                     1.0f, 0.0f, 1000.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7.5f);
    ImGui::DragFloat(I18n::TrId("profiles_avoid_honour"), &prof->avoidHonourAbovePct,
                     1.0f, 0.0f, 100.0f, "%.0f%%", ImGuiSliderFlags_AlwaysClamp);
}

static void DrawDisplayTab(Settings& s) {
    ImGui::Checkbox(I18n::TrId("display_draw_best_path"), &s.drawBestPath);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 11.0f);
    ImGui::SliderFloat(I18n::TrId("display_frame_thickness"), &s.frameThickness, 1.0f, 6.0f, "%.1f",
                       ImGuiSliderFlags_AlwaysClamp);
    ImGui::ColorEdit4(I18n::TrId("display_best_path_color"), &s.bestPathColor.x, ImGuiColorEditFlags_NoInputs);
    ImGui::Separator();
    ImGui::Checkbox(I18n::TrId("display_show_dashboard"), &s.dashboardVisible);
    ImGui::Checkbox(I18n::TrId("display_auto_show"), &s.dashboardAutoShow);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(I18n::Tr("display_toggle_hotkey"));
    SameLineIfFits(ImGui::GetStyle().ItemSpacing.x,
                   (std::max)(ImGui::GetFontSize() * 7.0f, PluginUi::ButtonWidth(PluginUi::KeyName(s.toggleVk))) +
                       ImGui::GetStyle().ItemSpacing.x +
                       PluginUi::ButtonWidth(I18n::KitText("plugin_kit_clear", "Clear")));
    PluginUi::HotkeyCapture("##toggle_hotkey", &s.toggleVk, I18n::Tr("display_hotkey_tip"));
    ImGui::SeparatorText(I18n::Tr("display_timers"));
    ImGui::Checkbox(I18n::TrId("display_timer_overlay"), &s.timerOverlayEnabled);
    Tooltip(I18n::Tr("display_timer_overlay_tip"));
    ImGui::Checkbox(I18n::TrId("display_show_floor_line"), &s.timerShowFloorLine);
    ImGui::Checkbox(I18n::TrId("display_show_room_line"), &s.timerShowRoomLine);
    ImGui::Checkbox(I18n::TrId("display_debug_log"), &s.timerDebugLog);
}

static void DrawOverlaysTab(Settings& s) {
    const float gap = ImGui::GetFontSize();
    ImGui::Checkbox(I18n::TrId("overlays_portals"), &s.showPortals); ImGui::SameLine();
    ImGui::ColorEdit4("##pc", &s.portalColor.x, ImGuiColorEditFlags_NoInputs);
    SameLineIfFits(gap, CheckboxWithColorWidth(I18n::Tr("overlays_levers")));
    ImGui::Checkbox(I18n::TrId("overlays_levers"), &s.showLevers); ImGui::SameLine();
    ImGui::ColorEdit4("##lc", &s.leverColor.x, ImGuiColorEditFlags_NoInputs);
    SameLineIfFits(gap, CheckboxWithColorWidth(I18n::Tr("overlays_crystals")));
    ImGui::Checkbox(I18n::TrId("overlays_crystals"), &s.showCrystals); ImGui::SameLine();
    ImGui::ColorEdit4("##cc", &s.crystalColor.x, ImGuiColorEditFlags_NoInputs);

    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
    ImGui::SliderFloat(I18n::TrId("overlays_poi_size"), &s.poiRadius, 4.0f, 20.0f, "%.0f",
                       ImGuiSliderFlags_AlwaysClamp);
    SameLineIfFits(gap, ImGui::CalcTextSize(I18n::Tr("overlays_room_bounds")).x);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyle().Colors[ImGuiCol_TextDisabled]);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(I18n::Tr("overlays_room_bounds"));
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();

    ImGui::Separator();

    ImGui::Checkbox(I18n::TrId("overlays_chests"), &s.showChests);
    SameLineIfFits(gap, CheckboxWidth(I18n::Tr("overlays_labels")));
    ImGui::Checkbox(I18n::TrId("overlays_labels"), &s.showChestLabels);
    Tooltip(I18n::Tr("overlays_labels_tip"));
    SameLineIfFits(gap, ImGui::GetFontSize() * 9.0f + ImGui::GetStyle().ItemInnerSpacing.x +
                            ImGui::CalcTextSize(I18n::Tr("overlays_circle_size")).x);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 9.0f);
    ImGui::SliderFloat(I18n::TrId("overlays_circle_size"), &s.chestRadius, 2.0f, 16.0f, "%.0f",
                       ImGuiSliderFlags_AlwaysClamp);

    ImGui::TextDisabled("%s", I18n::Tr("overlays_ring_hint"));

    if (ImGui::SmallButton(I18n::TrId("overlays_show_all"))) for (auto& t : s.chestTypes) t.show = true;
    ImGui::SameLine();
    if (ImGui::SmallButton(I18n::TrId("overlays_hide_all"))) for (auto& t : s.chestTypes) t.show = false;
    ImGui::SameLine();
    if (ImGui::SmallButton(I18n::TrId("overlays_reset"))) s.chestTypes = DefaultChestTypes();
    Tooltip(I18n::Tr("overlays_reset_tip"));

    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(4.0f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(2.0f, 1.0f));
    if (ImGui::BeginTable("chest_types", 4,
            ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingFixedFit,
            ImVec2(0.0f, 320.0f))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn(I18n::TrId("overlays_col_on"),    ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(I18n::TrId("overlays_col_color"), ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableSetupColumn(I18n::TrId("overlays_col_cache"), ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn(I18n::TrId("overlays_col_ring"),  ImGuiTableColumnFlags_WidthFixed);
        ImGui::TableHeadersRow();
        for (size_t i = 0; i < s.chestTypes.size(); ++i) {
            auto& t = s.chestTypes[i];
            const ChestTypeInfo* info = FindChestTypeInfo(t.id);
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::Checkbox("##show", &t.show);
            ImGui::TableNextColumn(); ImGui::ColorEdit4("##col", &t.color.x,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel);
            ImGui::TableNextColumn(); ImGui::TextUnformatted(ChestName(t.id, info ? info->uiName : t.id).c_str());
            ImGui::TableNextColumn(); ImGui::Checkbox("##hl", &t.highlight);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar(2);
}

void DrawSettingsPanel(Settings& s, RunDatabase* db, HistoryUIState* hist,
                       AfflictionIcons* icons, int64_t liveRunId, const PlayerDefenses* defenses) {
    if (ImGui::BeginTabBar("sekhema_settings")) {
        if (ImGui::BeginTabItem(I18n::TrId("tab_display")))  { DrawDisplayTab(s);  ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(I18n::TrId("tab_profiles"))) { DrawProfilesTab(s, icons, defenses); ImGui::EndTabItem(); }
        if (ImGui::BeginTabItem(I18n::TrId("tab_overlays"))) { DrawOverlaysTab(s); ImGui::EndTabItem(); }
        if (db && hist && ImGui::BeginTabItem(I18n::TrId("tab_history"))) { DrawHistoryTab(*db, *hist, liveRunId); ImGui::EndTabItem(); }
        ImGui::EndTabBar();
    }
}

} // namespace sekhema
