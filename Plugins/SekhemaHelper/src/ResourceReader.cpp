#include "ResourceReader.h"

#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>

namespace sekhema {

static uintptr_t Follow(const PluginSDK::Context* ctx, uintptr_t root,
                        std::initializer_list<int> path) {
    if (!ctx || !root) return 0;
    std::vector<int> idx(path);
    return ctx->Ui.FollowPath(root, idx.data(), static_cast<int>(idx.size()));
}

// Parse the integer shown by a leaf UI element. The displayed number is the
// leaf's StringId StdWString, read host-side and delivered as UTF-8 by the
// Sekhema service (Ui.GetStringId reads the same canonical field but narrows
// non-ASCII to '?', which would mangle NBSP thousands separators). The string
// may carry a delta suffix like "152(+0)" or an icon glyph, so parse the
// LEADING digit run only (skipping thousands separators, incl. the UTF-8 NBSP
// pair 0xC2 0xA0) and stop at the first terminator — NOT strip-all, which
// would read "152(+0)" as 1520.
// -1 when the element shows no number at all (an empty or a non-numeric text).
static int ParseUiInt(const PluginSDK::Context* ctx, uintptr_t el) {
    if (!ctx || !el) return -1;
    std::string s = ctx->Sekhema.GetUiStringId(el);
    long long v = 0; bool started = false;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= '0' && c <= '9') {
            v = v * 10 + (c - '0'); started = true;
            if (v > 1'000'000'000LL) break;
        } else if (c == ',' || c == '.' || c == ' ') {
            continue;            // thousands separator within the number
        } else if (c == 0xC2 && i + 1 < s.size() &&
                   static_cast<unsigned char>(s[i + 1]) == 0xA0) {
            ++i;                 // UTF-8 NBSP thousands separator
            continue;
        } else if (started) {
            break;               // terminator after the number (delta suffix / glyph)
        }
    }
    return started ? static_cast<int>(v) : -1;
}

SekhemaResources ReadResources(const PluginSDK::Context* ctx, uintptr_t /*trialPanel*/) {
    SekhemaResources r;
    if (!ctx) return r;

    // CE-verified on 0.5: the trial resource HUD lives under the "GameUi anchor" =
    // the inventory root's parent. anchor.child[13] = { water@0, keys@1..3, honour@5 }.
    // PoE2 1.0 creates more children of that anchor, so the index may now name
    // another element: its SHAPE decides, all or nothing. Six or more children;
    // children 0..3 show a number in their child 1; child 5 is the honour bar's
    // frame (width > 0) whose child 1 is the fill, no wider than the frame. Any
    // miss leaves every value at 0 and valid == false (nothing shown, no advice
    // from resources), never a number read off another element.
    constexpr int kHud = 13;
    uintptr_t inv    = ctx->Ui.GetUiRoot();
    uintptr_t anchor = inv ? ctx->Ui.Read(inv).ParentAddress : 0;
    if (!anchor) return r;
    const uintptr_t hud = Follow(ctx, anchor, {kHud});
    if (!hud || ctx->Ui.Read(hud).ChildCount < 6) return r;

    const uintptr_t frame = Follow(ctx, anchor, {kHud, 5});
    const uintptr_t fill  = Follow(ctx, anchor, {kHud, 5, 1});
    if (!frame || !fill) return r;
    const PluginSDK::UiElement fe = ctx->Ui.Read(fill);
    const PluginSDK::UiElement fr = ctx->Ui.Read(frame);
    if (fe.ParentAddress != frame || !(fr.UnscaledWidth > 0.0f) || !(fe.UnscaledWidth >= 0.0f) ||
        fe.UnscaledWidth > fr.UnscaledWidth * 1.01f)
        return r;

    const int water  = ParseUiInt(ctx, Follow(ctx, anchor, {kHud, 0, 1}));
    const int bronze = ParseUiInt(ctx, Follow(ctx, anchor, {kHud, 1, 1}));
    const int silver = ParseUiInt(ctx, Follow(ctx, anchor, {kHud, 2, 1}));
    const int gold   = ParseUiInt(ctx, Follow(ctx, anchor, {kHud, 3, 1}));
    if (water < 0 || bronze < 0 || silver < 0 || gold < 0) return r;

    r.honourPct   = std::clamp(100.0f * fe.UnscaledWidth / fr.UnscaledWidth, 0.0f, 100.0f);
    r.sacredWater = water;
    r.keysBronze  = bronze;
    r.keysSilver  = silver;
    r.keysGold    = gold;
    r.valid       = true;
    return r;
}

} // namespace sekhema
