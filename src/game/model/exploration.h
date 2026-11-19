#pragma once

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include "game/core/types.h"

class Exploration {
public:
    static constexpr int patchSize = 8;

    void update(double dt, SDL_FPoint foot);

    float opacity(int x, int y) const {
        const auto entry = revealed.find(key(x, y));
        if (entry == revealed.end()) return 1.0f;
        return std::clamp(1.0f - (time - entry->second) / 0.32f, 0.0f, 1.0f);
    }

    bool visible(SDL_FPoint world) const;

    bool touchedPatch(int x, int y) const { return touched.contains(key(x, y)); }
    float elapsed() const { return time; }

private:
    float time = 0.0f;
    std::unordered_map<int, float> revealed;
    std::unordered_set<int> touched;

    static int key(int x, int y) { return y * (TILE_SIZE + 1) + x; }
};
