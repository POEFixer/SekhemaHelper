#include "ResourceReader.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace sekhema {

// The first number of a text the game shows, -1 when it has none. The text may carry a
// delta suffix like "152(+0)" or an icon glyph, so only the LEADING digit run counts
// (thousands separators skipped, incl. the UTF-8 NBSP pair 0xC2 0xA0): stripping every
// other character would read "152(+0)" as 1520.
static int LeadingInt(std::string_view s) {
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

// The game writes this text from one format in every language: "<label> <white>{{0}/{1}}".
bool ParseHonour(const std::string& text, int& current, int& maximum) {
    const size_t open = text.rfind('{');
    if (open == std::string::npos) return false;
    const std::string_view inner = std::string_view(text).substr(open + 1);
    const size_t slash = inner.find('/');
    if (slash == std::string_view::npos) return false;
    const int first = LeadingInt(inner.substr(0, slash));
    const int second = LeadingInt(inner.substr(slash + 1));
    if (first < 0 || second < 0) return false;
    current = first;
    maximum = second;
    return true;
}

// The resource bar told by its content: six or more children; children 0..3 (Sacred Water,
// bronze, silver, gold keys) show a number in their child 1; child 4 is the Honour text;
// child 5 the Honour bar's frame. The numbers are the leaves' StringId strings, which the
// Sekhema service delivers as UTF-8 (Ui.GetStringId narrows non-ASCII separators).
// Fills `r` only when everything reads.
static bool ReadBar(const PluginSDK::Context* ctx, uintptr_t bar, SekhemaResources& r) {
    if (!bar || ctx->Ui.Read(bar).ChildCount < 6) return false;

    int honour = 0, honourMax = 0;
    const uintptr_t text = ctx->Ui.GetChildAt(bar, 4);
    if (!text || !ParseHonour(ctx->Sekhema.GetUiStringId(text), honour, honourMax)) return false;
    const uintptr_t frame = ctx->Ui.GetChildAt(bar, 5);
    if (!frame || !(ctx->Ui.Read(frame).UnscaledWidth > 0.0f)) return false;

    int numbers[4] = {};
    for (int i = 0; i < 4; ++i) {
        const int path[2] = { i, 1 };
        const uintptr_t leaf = ctx->Ui.FollowPath(bar, path, 2);
        numbers[i] = leaf ? LeadingInt(ctx->Sekhema.GetUiStringId(leaf)) : -1;
        if (numbers[i] < 0) return false;
    }

    r.honourCurrent = honour;
    r.honourMax     = honourMax;
    r.honourPct     = honourMax > 0 ? (std::min)(100.0f * honour / honourMax, 100.0f) : 0.0f;
    r.sacredWater   = numbers[0];
    r.keysBronze    = numbers[1];
    r.keysSilver    = numbers[2];
    r.keysGold      = numbers[3];
    r.valid         = true;
    return true;
}

SekhemaResources ReadResources(const PluginSDK::Context* ctx, ResourceBarMemo& memo, uint64_t nowMs) {
    SekhemaResources r;
    if (!ctx) return r;
    const uintptr_t inventory = ctx->Ui.GetUiRoot();
    const uintptr_t parent = inventory ? ctx->Ui.Read(inventory).ParentAddress : 0;
    if (!parent) return r;

    // The bar is a child of the inventory root's parent. The game moves children of that
    // element while it runs (one of the first goes to the end, so every later child is one
    // place earlier), so the last place is only the first guess.
    for (int index = memo.index; index >= 0 && index >= memo.index - 1; --index) {
        if (ReadBar(ctx, ctx->Ui.GetChildAt(parent, index), r)) {
            memo.index = index;
            return r;
        }
    }

    // One pass over all children, at most once a second. Two bars are none.
    if (nowMs < memo.nextSearchMs) return r;
    memo.nextSearchMs = nowMs + 1000;
    const std::vector<uintptr_t> children = ctx->Ui.GetChildren(parent);
    int found = -1;
    for (size_t i = 0; i < children.size(); ++i) {
        SekhemaResources candidate;
        if (!ReadBar(ctx, children[i], candidate)) continue;
        if (found >= 0) return SekhemaResources{};
        found = static_cast<int>(i);
        r = candidate;
    }
    if (found >= 0) memo.index = found;
    return r;
}

} // namespace sekhema
