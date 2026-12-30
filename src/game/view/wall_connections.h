#pragma once

#include "game/model/tile_model.h"
#include <unordered_map>

// Each column of village_wall_links is one combination of open edges,
// ordered by its nonzero mask. Directions are relative to the screen.
class WallConnections {
    static constexpr int stride=TILE_SIZE+2;
    std::unordered_map<int,float> floors;

    static int key(SDL_FPoint foot) {
        const auto tile=TileModel::worldToTile(foot.x,foot.y);
        return int(std::round(tile.x))+stride*int(std::round(tile.y));
    }

public:
    enum Edge { BackLeft=1, BackRight=2, FrontLeft=4, FrontRight=8 };

    void add(SDL_FPoint foot,float elevation) {
        floors.emplace(key(foot),elevation);
    }

    int mask(SDL_FPoint foot) const {
        const int center=key(foot);
        const auto here=floors.find(center);
        if (here==floors.end()) return 0;
        const auto edge=[&](int offset,Edge bit) {
            const auto other=floors.find(center+offset);
            return other!=floors.end() && std::abs(other->second-here->second)<.5f ? int(bit) : 0;
        };
        return edge(-1,BackLeft) | edge(-stride,BackRight) |
               edge(stride,FrontLeft) | edge(1,FrontRight);
    }
};
