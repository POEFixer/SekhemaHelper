#include "RoomClassifier.h"
#include "AfflictionCatalog.h"

namespace sekhema {

void ClassifyFk(SekhemaRoom& room, const std::string& tablePath,
                const std::string& rowId, const std::string& rowName,
                std::string* outFloorTileset) {
    if (tablePath.empty()) return;

    if (HasSubI(tablePath, "SanctumPersistentEffects")) {
        // The English name by the row Id: a localized client gives a translated rowName, which
        // no weight table and no catalog entry knows.
        if (const char* en = AfflictionNameForRowId(rowId.c_str()))
            room.affliction = en;
        else if (!rowName.empty())
            room.affliction = rowName;   // a row the catalog lacks (a boon, a new curse)
    } else if (HasSubI(tablePath, "SanctumRooms")) {
        if (rowId.empty()) return;
        if (outFloorTileset && outFloorTileset->empty()) {
            auto parts = SplitOn(rowId, '_');
            if (parts.size() >= 2 && !parts[0].empty()) *outFloorTileset = parts[0];
        }
        if (HasSubI(rowId, "Treasure")) {
            std::string rw = MapReward(rowId);
            if (!rw.empty()) room.reward = rw;
        } else {
            std::string t = ExtractRoomType(rowId);
            if (!t.empty()) room.roomType = t;
        }
    }
}

} // namespace sekhema
