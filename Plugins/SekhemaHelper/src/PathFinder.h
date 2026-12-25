#pragma once
#include "Model.h"

namespace sekhema {
// Marks the best path from the current room to the deepest reachable layer and fills every
// room's pathScore. Needs every room.score.
void ComputeBestPath(SekhemaFloor& floor);
}
