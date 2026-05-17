#pragma once
#include <SDL3/SDL.h>
#include "game/model/tile_model.h"

class TileRenderer {
public:
    TileRenderer(SDL_Renderer* renderer, TileModel& model)
            : renderer(renderer), model(model) {}

    void render(const float cameraZoom, const float cameraOffsetX, const float cameraOffsetY, const int screenWidth, const int screenHeight) {
        const float invTileW = 1.0f / (cameraZoom * (TILE_WIDTH / 2.0f));
        const float invTileH = 1.0f / (cameraZoom * (TILE_HEIGHT / 2.0f));

        auto screenToMap = [&](const float sx, const float sy) {
            const float normX = (sx - cameraOffsetX) * invTileW;
            const float normY = (sy - cameraOffsetY) * invTileH;
            return std::make_pair((normX + normY) / 2.0f, (normY - normX) / 2.0f);
        };

        auto tl = screenToMap(0, 0);
        auto tr = screenToMap(screenWidth, 0);
        auto bl = screenToMap(0, screenHeight);
        auto br = screenToMap(screenWidth, screenHeight);

        int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
        int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
        int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
        int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

        minX = std::clamp(minX, 0, TileModel::MAP_SIZE - 1);
        maxX = std::clamp(maxX, 0, TileModel::MAP_SIZE - 1);
        minY = std::clamp(minY, 0, TileModel::MAP_SIZE - 1);
        maxY = std::clamp(maxY, 0, TileModel::MAP_SIZE - 1);

        // Vertices indices for a 4-point polygon (Diamond)
        const int indices[6] = { 0, 1, 2, 0, 2, 3 };

        // 3. Draw ONLY the visible tiles!
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {
            }
        }
    }

    
private:
    SDL_Renderer* renderer;
    TileModel& model;
};
