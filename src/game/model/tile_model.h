#pragma once
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <cstdint>
#include <random>
#include <vector>

#include "engine/utils/PerlinNoise.hpp"
#include "game/core/types.h"

class TileModel {
public:
    TileModel(const Selection &selection)  {
        this->selection = selection;
        std::uint64_t WORLD_SEED = 0;
        Color selectionColor = selection.selectionColor;
        // Put the color in the high 32 bits
        WORLD_SEED |= (static_cast<std::uint64_t>(selectionColor.r) << 56);
        WORLD_SEED |= (static_cast<std::uint64_t>(selectionColor.g) << 48);
        WORLD_SEED |= (static_cast<std::uint64_t>(selectionColor.b) << 40);
        WORLD_SEED |= (static_cast<std::uint64_t>(selectionColor.a) << 32);
        WORLD_SEED |= (static_cast<std::uint64_t>(selection.x) << 16);
        WORLD_SEED |= static_cast<std::uint64_t>(selection.y);
        // Use a 64-bit engine so the color and coordinates both contribute on every platform.
        perlinNoise = siv::PerlinNoise{std::mt19937_64{WORLD_SEED}};
    }

    Biome getBiome(const int x, const int y) {
        if (x < 0 || y < 0 || x >= TILE_SIZE || y >= TILE_SIZE) return Biome::ROCK;
        const int cx = x / TILE_CHUNK_SIZE;
        const int cy = y / TILE_CHUNK_SIZE;

        const std::uint32_t chunkKey = getChunkKey(cx, cy);

        auto it = chunkCache.find(chunkKey);
        // Check if the chunk is already generated
        if (it == chunkCache.end()) {
            generateChunk(cx, cy);
            it = chunkCache.find(chunkKey);
        }

        const int lx = x % TILE_CHUNK_SIZE;
        const int ly = y % TILE_CHUNK_SIZE;

        return it->second[ly * TILE_CHUNK_SIZE + lx];
    }

    bool isForestChunk(const int x, const int y) {
        // Only consider the "Top-Left" tile of a 4x4 block
        if (x % 4 != 0 || y % 4 != 0) return false;

        // Check if the center of this 4x4 block is a Forest biome
        // (x+2, y+2 is the center tile of the chunk)
        if (getBiome(x + 2, y + 2) != Biome::FOREST) return false;

        // Deterministic Hash for this specific 4x4 block
        std::uint32_t hash = x * 374761393 + y * 668265263;
        hash = (hash ^ (hash >> 13)) * 1274126177;

        // 10% Change that a forest spawns
        return (hash % 100) < 10;
    }

    bool isSolid(const int x, const int y) {
        const Biome b = getBiome(x, y);
        return b == Biome::ROCK;
    }

    static bool isWaterBiome(Biome biome) {
        return biome == Biome::DEEP_WATER || biome == Biome::SHALLOW_WATER;
    }

    // Integer map coordinates are the centers of the rendered isometric diamonds.
    static SDL_FPoint worldToTile(float x, float y) {
        return {x / TILE_WIDTH + y / TILE_HEIGHT, y / TILE_HEIGHT - x / TILE_WIDTH};
    }

    static SDL_FPoint tileToWorld(float x, float y) {
        return {(x - y) * (TILE_WIDTH * 0.5f), (x + y) * (TILE_HEIGHT * 0.5f)};
    }

    static SDL_FPoint clampWorldFoot(SDL_FPoint foot) {
        auto tile = worldToTile(foot.x, foot.y);
        // Leave room for the foot collider at every edge of the diamond-shaped map.
        constexpr float inset = 0.22f;
        tile.x = std::clamp(tile.x, -0.5f + inset, TILE_SIZE - 0.5f - inset);
        tile.y = std::clamp(tile.y, -0.5f + inset, TILE_SIZE - 0.5f - inset);
        return tileToWorld(tile.x, tile.y);
    }

    Biome getBiomeAtWorld(float x, float y) {
        const auto tile = worldToTile(x, y);
        return getBiome(static_cast<int>(std::floor(tile.x + 0.5f)),
                        static_cast<int>(std::floor(tile.y + 0.5f)));
    }

    // Ground contact of both feet on land, or the whole horizontal torso in water.
    // Exact diamond/rectangle overlap also catches tiny bank corners between samples.
    bool fitsSurface(SDL_FPoint foot, bool water) {
        const float halfWidth = water ? 26.0f : 22.0f;
        const float halfHeight = water ? 12.0f : 4.0f;
        const float centerY = foot.y - (water ? 10.0f : 2.0f);
        const auto low = worldToTile(foot.x - halfWidth, centerY - halfHeight);
        const auto high = worldToTile(foot.x + halfWidth, centerY + halfHeight);
        const auto otherLow = worldToTile(foot.x + halfWidth, centerY - halfHeight);
        const auto otherHigh = worldToTile(foot.x - halfWidth, centerY + halfHeight);
        for (int ty = static_cast<int>(std::floor(otherLow.y + 0.5f)); ty <= static_cast<int>(std::floor(otherHigh.y + 0.5f)); ++ty) {
            for (int tx = static_cast<int>(std::floor(low.x + 0.5f)); tx <= static_cast<int>(std::floor(high.x + 0.5f)); ++tx) {
                const auto biome = getBiome(tx, ty);
                if (biome != Biome::ROCK && isWaterBiome(biome) == water) continue;
                const auto center = tileToWorld(static_cast<float>(tx), static_cast<float>(ty));
                const float gapX = std::max(0.0f, std::abs(center.x - foot.x) - halfWidth);
                const float gapY = std::max(0.0f, std::abs(center.y - centerY) - halfHeight);
                if (gapX / (TILE_WIDTH * 0.5f) + gapY / (TILE_HEIGHT * 0.5f) < 1.0f) return false;
            }
        }
        return true;
    }

    static constexpr float currentSpeed = 8.0f;

    // Rivers follow the .5 contour of the river noise. Its rotated gradient
    // gives a coherent tangent, with the same orientation along the whole bend.
    // Coastal shallows and lakes have no river current.
    SDL_FPoint getCurrentAtWorld(float x, float y) {
        if (!isWaterBiome(getBiomeAtWorld(x, y))) return {0, 0};
        const auto tile = worldToTile(x, y);
        const double height = perlinNoise.normalizedOctave2D_01(tile.x * 0.004, tile.y * 0.004, 4, 0.5);
        if (height < 0.25 || height >= 0.85) return {0, 0};
        auto river = [&](double tx, double ty) {
            return perlinNoise.normalizedOctave2D_01(tx * 0.015 + 500, ty * 0.015 + 500, 2, 0.5);
        };
        const float gx = static_cast<float>(river(tile.x + 0.5, tile.y) - river(tile.x - 0.5, tile.y));
        const float gy = static_cast<float>(river(tile.x, tile.y + 0.5) - river(tile.x, tile.y - 0.5));
        const auto tangent = tileToWorld(-gy, gx);
        const float length = std::hypot(tangent.x, tangent.y);
        if (length < 0.00001f) return {0, 0};
        return {tangent.x / length * currentSpeed, tangent.y / length * currentSpeed};
    }

    static constexpr float maxElevation = 24.0f;

    // Vertex (x,y) is shared by four tiles, at tile coordinates (x-.5,y-.5).
    // The extra height field leaves biome generation and collision coordinates intact.
    float getElevationAtVertex(int x, int y) {
        x = std::clamp(x, 0, TILE_SIZE);
        y = std::clamp(y, 0, TILE_SIZE);
        const auto key = getChunkKey(x, y);
        if (const auto it = elevationCache.find(key); it != elevationCache.end()) return it->second;
        // Distance to the actual water-tile boundary, rather than square rings.
        // A smooth beach profile avoids abrupt ledges and angular river banks.
        constexpr int shoreRadius = 6;
        float shoreDistance = static_cast<float>(shoreRadius);
        for (int dy = -shoreRadius; dy < shoreRadius; ++dy) {
            for (int dx = -shoreRadius; dx < shoreRadius; ++dx) {
                if (!isWaterBiome(getBiome(x + dx, y + dy))) continue;
                const float gapX = static_cast<float>(std::max({-dx - 1, dx, 0}));
                const float gapY = static_cast<float>(std::max({-dy - 1, dy, 0}));
                const float distance = std::hypot(gapX, gapY);
                if (distance == 0.0f) {
                    elevationCache[key] = 0.0f;
                    return 0.0f;
                }
                shoreDistance = std::min(shoreDistance, distance);
            }
        }
        const float t = shoreDistance / shoreRadius;
        const float coast = t * t * (3.0f - 2.0f * t);
        // Broad hills with only a little small-scale detail, not a peak per tile.
        const double noise = perlinNoise.normalizedOctave2D_01(
            (x - 0.5) * 0.035 + 137.2, (y - 0.5) * 0.035 - 83.4, 3, 0.35);
        const float height = std::clamp(static_cast<float>((noise - 0.2) / 0.6), 0.0f, 1.0f)
                           * maxElevation * coast;
        elevationCache[key] = height;
        return height;
    }

    float getElevationAtWorld(float x, float y) {
        const auto tile = worldToTile(x, y);
        const int tx = static_cast<int>(std::floor(tile.x + 0.5f));
        const int ty = static_cast<int>(std::floor(tile.y + 0.5f));
        const float u = tile.x + 0.5f - tx;
        const float v = tile.y + 0.5f - ty;
        const float top = getElevationAtVertex(tx, ty);
        const float right = getElevationAtVertex(tx + 1, ty);
        const float bottom = getElevationAtVertex(tx + 1, ty + 1);
        const float left = getElevationAtVertex(tx, ty + 1);
        // Match the two triangles drawn by TileRenderer, not a different curved surface.
        return u >= v ? top * (1.0f - u) + right * (u - v) + bottom * v
                      : top * (1.0f - v) + bottom * u + left * (v - u);
    }

    bool canOccupy(SDL_FPoint foot) {
        // Water is traversable; a small foot collider keeps the body clear of rocks.
        for (const auto offset : {SDL_FPoint{0, 0}, {5, 0}, {-5, 0}, {0, 3}, {0, -3}}) {
            if (getBiomeAtWorld(foot.x + offset.x, foot.y + offset.y) == Biome::ROCK) return false;
        }
        return true;
    }
private:
    Selection selection{};
    siv::PerlinNoise perlinNoise;
    std::unordered_map<std::uint32_t, std::vector<Biome>> chunkCache;
    std::unordered_map<std::uint32_t, float> elevationCache;

    // The chunk key is the x-axis on the high 16 bits and the
    // y-axis on the low 16 bits
    static uint32_t getChunkKey(const int cx, const int cy) {
        return (cx << 16) | cy;
    }

    void generateChunk(const int cx, const int cy) {
        std::vector<Biome> biomes(TILE_CHUNK_SIZE * TILE_CHUNK_SIZE);

        for (int ly = 0; ly < TILE_CHUNK_SIZE; ly++) {
            for (int lx = 0; lx < TILE_CHUNK_SIZE; lx++) {
                const int x = cx * TILE_CHUNK_SIZE + lx;
                const int y = cy * TILE_CHUNK_SIZE + ly;

                // Base terrain height
                const double height = perlinNoise.normalizedOctave2D_01(x * 0.004, y * 0.004, 4, 0.5);

                Biome b;

                // Reject biomes that don't need Rivers or Moisture
                if (height < 0.20) {
                    b = Biome::DEEP_WATER;
                } else if (height < 0.25) {
                    b = Biome::SHALLOW_WATER;
                } else if (height >= 0.85) {
                    b = Biome::SNOW;
                } else { // Now we are guaranteed to be on land
                    // River Generation
                    const double rNoise = perlinNoise.normalizedOctave2D_01(x * 0.015 + 500, y * 0.015 + 500, 2, 0.5);
                    const double riverDist = std::abs(rNoise - 0.5) * 2.0;

                    if (riverDist < 0.04) {
                        b = Biome::SHALLOW_WATER;
                    } else if (height < 0.28) {
                        b = Biome::SAND;
                    } else if (height < 0.65) {
                        // Moisture
                        const double moisture = perlinNoise.normalizedOctave2D_01(x * 0.008 + 100, y * 0.008 + 100, 2, 0.5);
                        b = (moisture > 0.55) ? Biome::FOREST : Biome::GRASS;
                    } else if (height < 0.75) {
                        b = Biome::DIRT;
                    } else { // height >= 0.75 && height < 0.85
                        b = Biome::ROCK;
                    }
                }
                biomes[ly * TILE_CHUNK_SIZE + lx] = b;
            }
        }
        chunkCache[getChunkKey(cx, cy)] = std::move(biomes);
    }
    static constexpr std::uint64_t SEED = 12345;
};
