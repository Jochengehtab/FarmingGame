#pragma once
#include <SDL3/SDL.h>
#include "game/model/tile_model.h"
extern uint32_t g_tilesRendered;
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

        minX = std::clamp(minX, 0, TILE_SIZE - 1);
        maxX = std::clamp(maxX, 0, TILE_SIZE - 1);
        minY = std::clamp(minY, 0, TILE_SIZE - 1);
        maxY = std::clamp(maxY, 0, TILE_SIZE - 1);

        // Vertices indices for a 4-point polygon (Diamond)
        const int indices[6] = { 0, 1, 2, 0, 2, 3 };

        // 3. Draw ONLY the visible tiles!
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {
                g_tilesRendered++;
                Biome biome = model.getBiome(tx, ty);
                SDL_Color color;

                switch (biome) {
                    case Biome::DEEP_WATER:    color = DEEP_WATER; break;
                    case Biome::SHALLOW_WATER: color = SHALLOW_WATER; break;
                    case Biome::SAND:          color = SAND; break;
                    case Biome::GRASS:         color = GRASS; break;
                    case Biome::FOREST:        color = FOREST; break;
                    case Biome::DIRT:          color = DIRT; break;
                    case Biome::ROCK:          color = ROCK; break;
                    case Biome::SNOW:          color = SNOW; break;
                }

                // Calculate Isometric Center Position on Screen
                float worldX = (tx - ty) * (TILE_WIDTH / 2.0f);
                float worldY = (tx + ty) * (TILE_HEIGHT / 2.0f);
                float screenX = (worldX * cameraZoom) + cameraOffsetX;
                float screenY = (worldY * cameraZoom) + cameraOffsetY;

                float halfW = (TILE_WIDTH / 2.0f) * cameraZoom;
                float halfH = (TILE_HEIGHT / 2.0f) * cameraZoom;

                // Add a half-pixel overlap to seal floating-point gaps
                const float overlap = 0.5f;

                // Create the 4 corners of the diamond
                SDL_Vertex vertices[4];
                vertices[0].position = { screenX, screenY - halfH - overlap }; // Top
                vertices[1].position = { screenX + halfW + overlap, screenY }; // Right
                vertices[2].position = { screenX, screenY + halfH + overlap }; // Bottom
                vertices[3].position = { screenX - halfW - overlap, screenY }; // Left

                for (auto & vertice : vertices) {
                    vertice.color = {
                        color.r / 255.0f,
                        color.g / 255.0f,
                        color.b / 255.0f,
                        color.a / 255.0f
                    };
                    vertice.tex_coord = { 0.0f, 0.0f };
                }

                // Render the diamond! Fast and GPU-batched by SDL3.
                SDL_RenderGeometry(renderer, nullptr, vertices, 4, indices, 6);
            }
        }
    }

    
private:
    SDL_Renderer* renderer;
    TileModel& model;
};
