
#pragma once
#include <SDL3/SDL.h>
#include <cassert>
#include <vector>
#include <algorithm>
#include <cmath>

#include "PerlinNoise.hpp"
#include "consts.h"

class Map {
public:
    explicit Map(SDL_Renderer* renderer) : renderer(renderer) {
        assert(renderer != nullptr);

        windowTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
            SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        assert(windowTexture != nullptr);

        SDL_SetTextureScaleMode(windowTexture, SDL_SCALEMODE_NEAREST);

        // Grab pixel format details so SDL_MapRGBA() can pack correctly
        fmt = SDL_GetPixelFormatDetails(SDL_PIXELFORMAT_RGBA8888);
        assert(fmt != nullptr);

        pixels = std::vector<Uint32>(MAP_WIDTH * MAP_HEIGHT, 0);
        data = std::vector<std::uint16_t>(MAP_WIDTH * MAP_HEIGHT, 0);
        heightLevel = std::vector(MAP_WIDTH * MAP_HEIGHT, 0.0);

        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                setThreshold(x, y, 1);
            }
        }

        generatePixelArtTerrain();
        updateTexture();
    }

    void generatePixelArtTerrain() {
        constexpr int gridW = MAP_WIDTH / pixelSize;
        constexpr int gridH = MAP_HEIGHT / pixelSize;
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
                    pixelColor = deepWater;
                }
                else if (height < seaLevel) {
                    pixelColor = shallowWater;
                }
                // Coast 
                else if (height < seaLevel + 0.03) {
                    pixelColor = sand;
                }
                // Grass
                else if (height < 0.60) {
                    pixelColor = grass;
                }
                else if (height < 0.70) {
                    pixelColor = forest;
                }
                // Highlands
                else if (height < 0.80) {
                    pixelColor = dirt;
                }
                else if (height < 0.90) {
                    pixelColor = rock;
                }
                else {
                    pixelColor = snow;
                }

                // Fill chunky block
                const int px = gx * pixelSize;
                const int py = gy * pixelSize;
                fillBlock(px, py, pixelSize, pixelColor.r, pixelColor.g, pixelColor.b, pixelColor.a);

                for (int by = 0; by < pixelSize; ++by) {
                    for (int bx = 0; bx < pixelSize; ++bx) {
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

    std::vector<double> heightLevel;

    [[nodiscard]] bool isSolid(const int x, const int y) const {
        return isSolid(idx(x, y));
    }

    [[nodiscard]] bool isSolid(const int index) const {
        // TODO use constants defined in consts.h here instead of hard coded values
        return heightLevel[index] >= 0.44;
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b, const int a) {
        if (!inBounds(x, y)) {
            return;
        }

        pixels[idx(x, y)] = SDL_MapRGBA(fmt, nullptr, r, g, b, a);
        dirty = true;
    }

    void setPixel(const int x, const int y, const int r, const int g, const int b) {
        setPixel(x, y, r, g, b, 255);
    }

    static Uint8 lerp8(const Uint8 a, const Uint8 b, double t) {
        t = std::clamp(t, 0.0, 1.0);
        const double v = static_cast<double>(a) + (static_cast<double>(b) - static_cast<double>(a)) * t;
        return static_cast<Uint8>(std::clamp(v, 0.0, 255.0));
    }

    void fillBlock(const int x0, const int y0, const int size, const int r, const int g, const int b, const int a) {
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                setPixel(x0 + x, y0 + y, r, g, b, a);
            }
        }
        dirty = true;
    }

    void render() {
        render(&frect);
    }

    void render(const SDL_FRect* dst) {
        // We only upload the image to the GPU if the image is dirty
        if (dirty) {
            updateTexture();
        }
        SDL_RenderTexture(renderer, windowTexture, nullptr, dst);
    }

    [[nodiscard]] SDL_Texture* getTexture() const { return windowTexture; }

    [[nodiscard]] static bool inBounds(const int x, const int y) {
        return x >= 0 && y >= 0 && x < MAP_WIDTH && y < MAP_HEIGHT;
    }

    [[nodiscard]] uint16_t getOwner(const int x, const int y) const {
        return data[idx(x, y)] >> 3 & 0b1'1111'1111;
    }

    void setOwner(const int x, const int y, const uint16_t owner) {
        assert(owner < 512);
        const int index = idx(x, y);
        data[index] = owner << 3 | data[index] & 0b1111'0000'0000'0111;
    }

    void removeOwner(const int x, const int y) {
        data[idx(x, y)] &= 0b1111'0000'0000'0111;
    }

    [[nodiscard]] int getThreshold(const int x, const int y) const { return data[idx(x, y)] & 0b111; }

    void setThreshold(const int x, const int y, const int value) {
        assert(value < 8);
        const int index = idx(x, y);
        data[index] = static_cast<std::uint16_t>(value) | data[index] & 0b1111'1111'1111'1000;
    }

    [[nodiscard]] Uint32 getPixel(const int x, const int y) const { return pixels[idx(x, y)]; }

    void setPixel(const int x, const int y, const Uint32 v) { pixels[idx(x, y)] = v; }

private:
    std::vector<Uint32> pixels;
    std::vector<std::uint16_t> data;

    SDL_Rect dstRect = { 50, 50, 100, 100 };
    SDL_FRect frect = {
        static_cast<float>(dstRect.x),
        static_cast<float>(dstRect.y),
        static_cast<float>(dstRect.w),
        static_cast<float>(dstRect.h)
    };

    void updateTexture() {
        constexpr int pitch = MAP_WIDTH * static_cast<int>(sizeof(Uint32));
        SDL_UpdateTexture(windowTexture, nullptr, pixels.data(), pitch);
        dirty = false;
    }

    SDL_Renderer* renderer = nullptr;
    SDL_Texture* windowTexture = nullptr;

    const SDL_PixelFormatDetails* fmt = nullptr;
    bool dirty = false;

    siv::PerlinNoise perlin{ 123545 };
};

