#pragma once

#include <cassert>
#include <vector>
#include "engine/utils/PerlinNoise.hpp"
#include "game/core/consts.h"

class MapModel {
public:
    MapModel() {
        // Initialize basic data
        data.assign(MAP_WIDTH * MAP_HEIGHT, 0);
        heightLevel.assign(MAP_WIDTH * MAP_HEIGHT, 0.0);
        pixels.resize(MAP_WIDTH * MAP_HEIGHT);

        generatePixelArtTerrain();
    }

    [[nodiscard]] bool isSolid(const int x, const int y) const {
        return isSolid(idx(x, y));
    }

    [[nodiscard]] bool isSolid(const int index) const {
        // TODO use constants defined in consts.h here instead of hard coded values in this cas 0.44
        return heightLevel[index] >= 0.44;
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

    [[nodiscard]] uint16_t getOwner(const int x, const int y) const {
        return (data[idx(x, y)] >> 3) & 0b1'1111'1111;
    }

    [[nodiscard]] int getThreshold(const int x, const int y) const { return data[idx(x, y)] & 0b111; }

    void setThreshold(const int x, const int y, const int value) {
        assert(value < 8);
        const int index = idx(x, y);
        data[index] = static_cast<std::uint16_t>(value) | (data[index] & 0b1111'1111'1111'1000);
    }

    void setOwner(const int x, const int y, const uint16_t owner) {
        assert(owner < 512);
        const int index = idx(x, y);
        data[index] = (owner << 3) | (data[index] & 0b1111'0000'0000'0111);
    }

    void removeOwner(const int x, const int y) {
        data[idx(x, y)] &= 0b1111'0000'0000'0111;
    }

    // Helper to pack into SDL_PIXELFORMAT_RGBA8888
    [[nodiscard]] static std::uint32_t packColor(const int r, const int g, const int b, const int a) {
        return (r << 24) | (g << 16) | (b << 8) | a;
    }

    static Color unpackColor(std::uint32_t packedColor) {
        Color color;
        color.r = (packedColor >> 24) & 0xFF;
        color.g = (packedColor >> 16) & 0xFF;
        color.b = (packedColor >> 8) & 0xFF;
        color.a = packedColor & 0xFF;
        return color;
    }

    [[nodiscard]] const std::vector<uint32_t>& getPixels() const { return pixels; }
    [[nodiscard]] bool isDirty() const { return dirty; }
    void clearDirty() { dirty = false; }

private:
    std::vector<uint16_t> data;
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
