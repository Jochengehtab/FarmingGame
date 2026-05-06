#pragma once
#include <SDL3/SDL.h>
#include <cmath>
#include <algorithm>
#include "game/model/tile_model.h"

class TileRenderer {
public:
    // Base dimensions of the isometric diamond (2:1 ratio is standard for 45 deg look)
    static constexpr float TILE_WIDTH = 64.0f;
    static constexpr float TILE_HEIGHT = 32.0f;

    TileRenderer(SDL_Renderer* renderer, TileModel& model)
        : renderer(renderer), model(model) {}

    void render(float cameraZoom, float cameraOffsetX, float cameraOffsetY, int screenWidth, int screenHeight) const {

        // 1. Math to calculate map coordinates from screen coordinates
        auto screenToMap = [&](float sx, float sy) {
            float worldX = (sx - cameraOffsetX) / cameraZoom;
            float worldY = (sy - cameraOffsetY) / cameraZoom;

            // Invert Isometric projection to find grid coords
            float tx = (worldX / (TILE_WIDTH / 2.0f) + worldY / (TILE_HEIGHT / 2.0f)) / 2.0f;
            float ty = (worldY / (TILE_HEIGHT / 2.0f) - worldX / (TILE_WIDTH / 2.0f)) / 2.0f;
            return std::make_pair(tx, ty);
        };

        // 2. Find which chunk of the diamond map is currently visible on the rectangle screen
        auto tl = screenToMap(0, 0);
        auto tr = screenToMap(screenWidth, 0);
        auto bl = screenToMap(0, screenHeight);
        auto br = screenToMap(screenWidth, screenHeight);

        int minX = static_cast<int>(std::floor(std::min({tl.first, tr.first, bl.first, br.first})));
        int maxX = static_cast<int>(std::ceil(std::max({tl.first, tr.first, bl.first, br.first})));
        int minY = static_cast<int>(std::floor(std::min({tl.second, tr.second, bl.second, br.second})));
        int maxY = static_cast<int>(std::ceil(std::max({tl.second, tr.second, bl.second, br.second})));

        // Clamp to map boundaries
        minX = std::clamp(minX, 0, TileModel::MAP_SIZE - 1);
        maxX = std::clamp(maxX, 0, TileModel::MAP_SIZE - 1);
        minY = std::clamp(minY, 0, TileModel::MAP_SIZE - 1);
        maxY = std::clamp(maxY, 0, TileModel::MAP_SIZE - 1);

        // Vertices indices for a 4-point polygon (Diamond)
        const int indices[6] = { 0, 1, 2, 0, 2, 3 };

        // 3. Draw ONLY the visible tiles!
        for (int ty = minY; ty <= maxY; ++ty) {
            for (int tx = minX; tx <= maxX; ++tx) {

                Biome biome = model.getBiome(tx, ty);
                SDL_Color color;

                switch (biome) {
                    case Biome::DEEP_WATER:    color = {20,  80,  150, 255}; break;
                    case Biome::SHALLOW_WATER: color = {50,  140, 220, 255}; break;
                    case Biome::SAND:          color = {230, 210, 130, 255}; break;
                    case Biome::GRASS:         color = {90,  190, 70,  255}; break;
                    case Biome::FOREST:        color = {40,  120, 50,  255}; break;
                    case Biome::DIRT:          color = {140, 100, 60,  255}; break;
                    case Biome::ROCK:          color = {160, 160, 160, 255}; break;
                    case Biome::SNOW:          color = {240, 250, 255, 255}; break;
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