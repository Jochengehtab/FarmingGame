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
