#pragma once
// PathArrows.h — where the direction arrows of an animated route stand. Pure (no ImGui).
//
// A route's length on the display follows terrain heights and a player position read out of
// game memory, so it can be any number: huge, infinite, not a number. The arrows are counted
// once, capped, and the caller loops on an integer: a float counter stepped along the length
// stops growing once the step is below its precision, and such a loop never ends.
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace sekhema {

inline constexpr int kMaxArrows = 2048;

// Arrows stand every `spacing` px, the first `firstFromEnd` px before the route's end, while
// they are still on the route: the number of k >= 0 with firstFromEnd + k * spacing < length.
// None for a length that is not a finite number, never more than kMaxArrows (those nearest
// the route's end).
inline int ArrowCount(float length, float firstFromEnd, float spacing) {
    if (!std::isfinite(length) || !std::isfinite(firstFromEnd) || !(spacing > 0.0f)) return 0;
    if (!(length > firstFromEnd)) return 0;
    const double count = std::ceil((static_cast<double>(length) - firstFromEnd) / spacing);
    return static_cast<int>((std::min)(count, static_cast<double>(kMaxArrows)));
}

// The segment `dist` px from the route's START stands on: the first one whose end is at or
// past it. `ends[i]` is the length up to the end of segment i. The arrows go from the route's
// end towards its start, so `segment` holds the previous arrow's segment (count - 1 before
// the first) and is only walked down: all arrows together walk the route once.
// False: no segment reaches `dist`.
inline bool SegmentAt(const float* ends, size_t count, float dist, size_t& segment) {
    if (count == 0) return false;
    if (segment >= count) segment = count - 1;
    if (!(ends[segment] >= dist)) return false;
    while (segment > 0 && ends[segment - 1] >= dist) --segment;
    return true;
}

} // namespace sekhema
