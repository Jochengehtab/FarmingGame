#pragma once

#include <cassert>
#include <cmath>
#include <unordered_map>
#include <vector>
#include <algorithm>
#include "engine/utils/PerlinNoise.hpp"

// Vibrant environments
enum class Biome : uint8_t {
    DEEP_WATER, SHALLOW_WATER, SAND, GRASS, FOREST, DIRT, ROCK, SNOW
};

class TileModel {
public:
    static constexpr int MAP_SIZE = 8192;
    static constexpr int CHUNK_SIZE = 32;

    TileModel(uint32_t seed = 123545) : perlin(seed) {}

    [[nodiscard]] Biome getBiome(int x, int y) {
        // Enforce map boundaries
        if (x < 0 || x >= MAP_SIZE || y < 0 || y >= MAP_SIZE) {
            return Biome::DEEP_WATER;
        }

        int cx = x / CHUNK_SIZE;
        int cy = y / CHUNK_SIZE;
        uint64_t cKey = getChunkKey(cx, cy);

        // Fetch from cache, or generate chunk if it's the first time it's seen
        auto it = chunkCache.find(cKey);
        if (it == chunkCache.end()) {
            generateChunk(cx, cy);
            it = chunkCache.find(cKey);
        }

        int lx = x % CHUNK_SIZE;
        int ly = y % CHUNK_SIZE;
        return it->second[ly * CHUNK_SIZE + lx];
    }

    [[nodiscard]] bool hasForestChunk(int x, int y) {
        // 1. Only consider the "Top-Left" tile of a 4x4 block
        if (x % 4 != 0 || y % 4 != 0) return false;

        // 2. Check if the center of this 4x4 block is a Forest biome
        // (x+2, y+2 is the center tile of the chunk)
        if (getBiome(x + 2, y + 2) != Biome::FOREST) return false;

        // 3. Deterministic Hash for this specific 4x4 block
        uint32_t hash = static_cast<uint32_t>(x) * 374761393 + static_cast<uint32_t>(y) * 668265263;
        hash = (hash ^ (hash >> 13)) * 1274126177;

        // 4. Give a 10% chance for a massive forest to spawn here
        return (hash % 100) < 10;
    }

    [[nodiscard]] bool isSolid(int x, int y) {
        Biome b = getBiome(x, y);
        return b == Biome::ROCK || b == Biome::DEEP_WATER || b == Biome::SHALLOW_WATER;
    }

private:
    siv::PerlinNoise perlin;

    // Cache to fix lag: Stores 32x32 tiles in a flat vector
    std::unordered_map<uint64_t, std::vector<Biome>> chunkCache;

    static uint64_t getChunkKey(int cx, int cy) {
        return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32) | static_cast<uint32_t>(cy);
    }

    // Generates a chunk of terrain only ONCE per area
    void generateChunk(int cx, int cy) {
        std::vector<Biome> biomes(CHUNK_SIZE * CHUNK_SIZE);

        for (int ly = 0; ly < CHUNK_SIZE; ++ly) {
            for (int lx = 0; lx < CHUNK_SIZE; ++lx) {
                int x = cx * CHUNK_SIZE + lx;
                int y = cy * CHUNK_SIZE + ly;

                // 1. Base Terrain Height
                double height = perlin.normalizedOctave2D_01(x * 0.004, y * 0.004, 4, 0.5);

                // 2. Moisture / Forestation
                double moisture = perlin.normalizedOctave2D_01(x * 0.008 + 100, y * 0.008 + 100, 2, 0.5);

                // 3. River Generation (Using the absolute value of noise creates narrow paths)
                double rNoise = perlin.normalizedOctave2D_01(x * 0.015 + 500, y * 0.015 + 500, 2, 0.5);
                double riverDist = std::abs(rNoise - 0.5) * 2.0; // Distance from the "center" of a river

                // Conditions for a river: Needs to be a narrow line, and only exists on land
                bool isRiver = (riverDist < 0.04) && (height > 0.25) && (height < 0.85);

                Biome b;
                if (isRiver) {
                    b = Biome::SHALLOW_WATER;
                } else if (height < 0.20) { // Drastically reduced from 0.40 to make fewer seas
                    b = Biome::DEEP_WATER;
                } else if (height < 0.25) {
                    b = Biome::SHALLOW_WATER;
                } else if (height < 0.28) {
                    b = Biome::SAND;
                } else if (height < 0.65) {
                    b = (moisture > 0.55) ? Biome::FOREST : Biome::GRASS;
                } else if (height < 0.75) {
                    b = Biome::DIRT;
                } else if (height < 0.85) {
                    b = Biome::ROCK;
                } else {
                    b = Biome::SNOW;
                }

                biomes[ly * CHUNK_SIZE + lx] = b;
            }
        }

        chunkCache[getChunkKey(cx, cy)] = std::move(biomes);
    }
};