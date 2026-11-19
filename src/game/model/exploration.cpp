#include "exploration.h"
#include <cmath>
#include "tile_model.h"

void Exploration::update(double dt, SDL_FPoint foot) {
    time += static_cast<float>(std::max(0.0, dt));
    constexpr float radius = 164.0f;
    const auto low = TileModel::worldToTile(foot.x - radius, foot.y - radius);
    const auto high = TileModel::worldToTile(foot.x + radius, foot.y + radius);
    const auto topRight = TileModel::worldToTile(foot.x + radius, foot.y - radius);
    const auto bottomLeft = TileModel::worldToTile(foot.x - radius, foot.y + radius);
    const int minX = std::max(0, static_cast<int>(std::floor(low.x)));
    const int minY = std::max(0, static_cast<int>(std::floor(topRight.y)));
    const int maxX = std::min(TILE_SIZE, static_cast<int>(std::ceil(high.x + 0.5f)));
    const int maxY = std::min(TILE_SIZE, static_cast<int>(std::ceil(bottomLeft.y + 0.5f)));
    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            const auto corner = TileModel::tileToWorld(x - 0.5f, y - 0.5f);
            if (std::hypot(corner.x - foot.x, (corner.y - foot.y) * 1.12f) > radius) continue;
            if (!revealed.try_emplace(key(x, y), time).second) continue;
            // Vertices on patch boundaries also belong to the preceding patch.
            for (int cy : {std::max(0, y - 1) / patchSize, y / patchSize})
                for (int cx : {std::max(0, x - 1) / patchSize, x / patchSize})
                    touched.insert(key(cx, cy));
        }
    }
}

bool Exploration::visible(SDL_FPoint world) const {
    const auto tile = TileModel::worldToTile(world.x, world.y);
    const float x = tile.x + 0.5f, y = tile.y + 0.5f;
    const int tx = static_cast<int>(std::floor(x)), ty = static_cast<int>(std::floor(y));
    if (tx < 0 || ty < 0 || tx >= TILE_SIZE || ty >= TILE_SIZE) return false;
    return std::lerp(std::lerp(opacity(tx, ty), opacity(tx+1, ty), x-tx),
                     std::lerp(opacity(tx, ty+1), opacity(tx+1, ty+1), x-tx), y-ty) < 0.5f;
}
