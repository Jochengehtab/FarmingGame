#pragma once

#include "game/model/map_model.h"
#include "game/model/entities/player.h"
#include "game/core/consts.h"
#include "game/core/consts.h"

class WorldModel {
public:
    WorldModel() {
        player = new Player(mapModel);
    }

    ~WorldModel() {
        delete player;
    }

    void selectTile(const int worldX, const int worldY) {
        if (!inBounds(worldX, worldY)) return;

        // Snap to grid logic
        const int sx = worldX / PIXEL_SIZE * PIXEL_SIZE;
        const int sy = worldY / PIXEL_SIZE * PIXEL_SIZE;

        selection.active = true;
        selection.x = sx;
        selection.y = sy;
        selection.selectionColor = MapModel::unpackColor(mapModel.getPixels()[idx(sx, sy)]);
    }

    void interactAt(const int worldX, const int worldY) const {
        if (!inBounds(worldX, worldY)) return;

        // Check for the legality of the spawn point
        // If the selected tile is solid, let the player claim it
        if (mapModel.isSolid(selection.x, selection.y)) {
            player->country->removeOldClaim();
            player->country->claim(selection.x, selection.y, 20, 20);
        }
    }

    [[nodiscard]] MapModel& getMap() { return mapModel; }
    [[nodiscard]] const Selection& getSelection() const { return selection; }
    [[nodiscard]] const Player* getPlayer() const { return player; }

private:
    MapModel mapModel;
    Player* player;
    Selection selection;
};