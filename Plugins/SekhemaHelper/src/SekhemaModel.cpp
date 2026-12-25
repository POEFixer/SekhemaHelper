#include "SekhemaModel.h"
#include "RoomClassifier.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace sekhema {

SekhemaFloor SekhemaReader::Read(uintptr_t panelAddr, const PluginSDK::Context* ctx) {
    SekhemaFloor floor;
    if (!ctx || !panelAddr) return floor;

    // Not valid: no trial floor here, or the floor object is being replaced or cannot be read
    // right now. Nothing smooths that over: this tick's snapshot has no floor.
    const PluginSDK::SekhemaFloor hdr = ctx->Sekhema.GetFloor(panelAddr);
    if (!hdr.valid) return floor;
    // roomCounts and choices both have one entry per layer.
    const int layerCount = static_cast<int>(hdr.roomCounts.size());
    if (layerCount <= 0) return floor;

    // The graph never changes within a floor, so this second call cannot tear against the header.
    floor.layers.resize(static_cast<size_t>(layerCount));
    for (const PluginSDK::SekhemaRoom& r : ctx->Sekhema.Rooms(panelAddr)) {
        if (r.layer < 0 || r.layer >= layerCount) continue;
        SekhemaRoom room;
        room.connections = r.connections;   // next-layer indices
        floor.layers[static_cast<size_t>(r.layer)].push_back(std::move(room));
    }
    // Every room the header counts, or no floor at all this time (the reads of one call can be
    // refused while the other's were not).
    for (int li = 0; li < layerCount; ++li)
        if (static_cast<int>(floor.layers[static_cast<size_t>(li)].size()) != hdr.roomCounts[static_cast<size_t>(li)])
            return SekhemaFloor{};

    const int choicesMade = hdr.counter & 7;
    for (int li = 0; li < layerCount; ++li) {
        uint8_t ch = hdr.choices[static_cast<size_t>(li)];
        if (ch != 0xFF && ch < static_cast<int>(floor.layers[li].size()))
            floor.layers[li][ch].isChosen = true;
    }
    floor.playerLayer = -1;
    floor.playerRoom  = -1;
    if (choicesMade > 0 && (choicesMade - 1) < layerCount) {
        floor.playerLayer = choicesMade - 1;
        uint8_t ch = hdr.choices[static_cast<size_t>(floor.playerLayer)];
        floor.playerRoom = (ch == 0xFF) ? -1 : static_cast<int>(ch);
    }

    // The host delivers an entry's layer and room index as read: checked against the graph here.
    for (const PluginSDK::SekhemaContentEntry& e : ctx->Sekhema.Content(panelAddr)) {
        if (e.layer < 0 || e.layer >= static_cast<int>(floor.layers.size())) continue;
        if (e.roomIndex < 0 ||
            e.roomIndex >= static_cast<int>(floor.layers[e.layer].size())) continue;
        SekhemaRoom& room = floor.layers[e.layer][e.roomIndex];
        for (const PluginSDK::SekhemaContentFk& fk : e.fks)
            ClassifyFk(room, fk.tablePath, fk.rowId, fk.rowName, &floor.floorTileset);
    }

    int classified = 0;
    for (const auto& layer : floor.layers)
        for (const auto& room : layer)
            if (!room.roomType.empty() || !room.affliction.empty() || !room.reward.empty())
                ++classified;

    // A graph alone is enough for a trial floor only inside a Sanctum zone (FindTrialPanel): any
    // UI element's pointer can resolve a plausible layer vector by chance, a classified room not.
    floor.structurePresent = (layerCount >= 2);
    floor.classifiedRooms  = classified;
    floor.valid            = (classified > 0);
    return floor;
}

} // namespace sekhema
