#pragma once

#include <cmath>
#include "game/model/entities/player.h"
#include "game/core/consts.h"
#include "game/core/types.h"
#include "engine/utils/PerlinNoise.hpp"

class WorldModel {
public:
    WorldModel() {
        // Initialize basic data
        heightLevel.assign(MAP_WIDTH * MAP_HEIGHT, 0.0);
        pixels.resize(MAP_WIDTH * MAP_HEIGHT);
        generatePixelArtTerrain();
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
        selection.selectionColor = unpackColor(pixels[idx(sx, sy)]);
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b, const int a) {
        if (!inBounds(x, y)) {
            return;
        }

        pixels[idx(x, y)] = packColor(r, g, b, a);
        dirty = true;
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b) {
        setPixel(x, y, r, g, b, 255);
    }

    // Helper to pack into SDL_PIXELFORMAT_RGBA8888
    [[nodiscard]] static std::uint32_t packColor(const int r, const int g, const int b, const int a) {
        return (r << 24) | (g << 16) | (b << 8) | a;
    }

    static Color unpackColor(std::uint32_t packedColor) {
        Color color{};
        color.r = (packedColor >> 24) & 0xFF;
        color.g = (packedColor >> 16) & 0xFF;
        color.b = (packedColor >> 8) & 0xFF;
        color.a = packedColor & 0xFF;
        return color;
    }

    [[nodiscard]] const std::vector<uint32_t>& getPixels() const { return pixels; }
    [[nodiscard]] bool isDirty() const { return dirty; }
    void clearDirty() { dirty = false; }

    [[nodiscard]] const Selection& getSelection() const { return selection; }
    [[nodiscard]] const Player* getPlayer() const { return player; }

private:
    Player* player;
    Selection selection;
    std::vector<double> heightLevel;
    std::vector<uint32_t> pixels;
    bool dirty = true;
    siv::PerlinNoise perlin{123545};

    void generatePixelArtTerrain() {
        constexpr int gridW = MAP_WIDTH / PIXEL_SIZE;
        constexpr int gridH = MAP_HEIGHT / PIXEL_SIZE;
        for (int gy = 0; gy < gridH; ++gy) {
            for (int gx = 0; gx < gridW; ++gx) {
                const double nx = static_cast<double>(gx) / static_cast<double>(gridW);
                const double ny = static_cast<double>(gy) / static_cast<double>(gridH);

                // Height in [0..1] using octave noise
                double height = perlin.normalizedOctave2D_01(nx * frequency, ny * frequency, octaves, persistence);

                // Optional contrast curve
                if constexpr (gammaOffset != 1.0) {
                    height = std::pow(std::clamp(height, 0.0, 1.0), gammaOffset);
                }

                SDL_Color pixelColor;

                // Water
                if (height < seaLevel - 0.03) {
                    pixelColor = DEEP_WATER;
                } else if (height < seaLevel) {
                    pixelColor = SHALLOW_WATER;
                }
                // Coast
                else if (height < seaLevel + 0.03) {
                    pixelColor = SAND;
                }
                // Grass
                else if (height < 0.60) {
                    pixelColor = GRASS;
                } else if (height < 0.70) {
                    pixelColor = FOREST;
                }
                // Highlands
                else if (height < 0.80) {
                    pixelColor = DIRT;
                } else if (height < 0.90) {
                    pixelColor = ROCK;
                } else {
                    pixelColor = SNOW;
                }

                // Fill chunky block
                const int px = gx * PIXEL_SIZE;
                const int py = gy * PIXEL_SIZE;
                fillBlock(px, py, pixelColor.r, pixelColor.g, pixelColor.b, pixelColor.a);

                for (int by = 0; by < PIXEL_SIZE; ++by) {
                    for (int bx = 0; bx < PIXEL_SIZE; ++bx) {
                        const int ix = px + bx;
                        const int iy = py + by;
                        heightLevel[idx(ix, iy)] = height;
                    }
                }
            }

            // After generating, we mark the texture as dirty so we update it
            dirty = true;
        }
    }

    void fillBlock(const int x0, const int y0, const int r, const int g, const int b, const int a) {
         for (int y = 0; y < PIXEL_SIZE; ++y) {
             for (int x = 0; x < PIXEL_SIZE; ++x) {
                 setPixel(x0 + x, y0 + y, r, g, b, a);
             }
         }
         dirty = true;
     }

};