#pragma once
#include "Model.h"

namespace sekhema {
// Marks the best path from the current room to the deepest reachable layer and fills every
// room's pathScore and nextOnPath. Needs every room.score.
void ComputeBestPath(SekhemaFloor& floor);
}
