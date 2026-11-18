#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <unordered_map>
#include <cstdint>
#include <random>
#include <vector>

#include "engine/utils/PerlinNoise.hpp"
#include "game/core/types.h"

class TileModel {
public:
    TileModel(const Selection &selection, Biome (*terrainOverride)(int, int) = nullptr)
        : terrainOverride(terrainOverride) {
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
        const auto& chunk = getChunk(x / TILE_CHUNK_SIZE, y / TILE_CHUNK_SIZE);
        return chunk.biomes[(y % TILE_CHUNK_SIZE) * TILE_CHUNK_SIZE + x % TILE_CHUNK_SIZE];
    }

    bool isRiverTile(int x, int y) {
        if (x < 0 || y < 0 || x >= TILE_SIZE || y >= TILE_SIZE) return false;
        const auto& chunk = getChunk(x / TILE_CHUNK_SIZE, y / TILE_CHUNK_SIZE);
        return (chunk.riverRows[y % TILE_CHUNK_SIZE] & (1u << (x % TILE_CHUNK_SIZE))) != 0;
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

    double riverNoiseAtTile(double x, double y) const {
        return perlinNoise.normalizedOctave2D_01(x * 0.015 + 500, y * 0.015 + 500, 2, 0.5);
    }

    // Rivers follow the .5 contour of the river noise. Its rotated gradient
    // gives a coherent tangent, with the same orientation along the whole bend.
    // Coastal shallows and lakes have no river current.
    SDL_FPoint getCurrentAtWorld(float x, float y) {
        if (!isWaterBiome(getBiomeAtWorld(x, y))) return {0, 0};
        const auto tile = worldToTile(x, y);
        const double height = perlinNoise.normalizedOctave2D_01(tile.x * 0.004, tile.y * 0.004, 4, 0.5);
        if (height < 0.25 || height >= 0.85) return {0, 0};
        return riverVelocityAtTile(tile.x, tile.y);
    }

    // The same tangent extends to mesh corners on the bank, where the player
    // current is masked out by the biome.
    SDL_FPoint riverVelocityAtTile(float x, float y) const {
        const float gx = static_cast<float>(riverNoiseAtTile(x + 0.5, y) - riverNoiseAtTile(x - 0.5, y));
        const float gy = static_cast<float>(riverNoiseAtTile(x, y + 0.5) - riverNoiseAtTile(x, y - 0.5));
        const auto tangent = tileToWorld(-gy, gx);
        const float length = std::hypot(tangent.x, tangent.y);
        if (length < 0.00001f) return {0, 0};
        return {tangent.x / length * currentSpeed, tangent.y / length * currentSpeed};
    }

    static constexpr float maxElevation = 36.0f;

    float trailAtVertex(int x, int y) const {
        if (terrainOverride) return 0.0f;
        const auto bend = perlinNoise.noise2D(x * 0.031 + 71.5, y * 0.028 - 33.0);
        const auto contour = perlinNoise.noise2D(x * 0.018 + 208.0, y * 0.019 + 54.0);
        const float distance = static_cast<float>(std::abs(contour + bend * 0.23));
        const float edge = std::clamp((distance - 0.024f) / 0.046f, 0.0f, 1.0f);
        return 1.0f - edge * edge * (3.0f - 2.0f * edge);
    }

    // Vertex (x,y) is shared by four tiles, at tile coordinates (x-.5,y-.5).
    // The extra height field leaves biome generation and collision coordinates intact.
    struct TerrainVertex { float height; float trail; };

    float getElevationAtVertex(int x, int y) { return terrainAtVertex(x, y).height; }

    TerrainVertex terrainAtVertex(int x, int y) {
        x = std::clamp(x, 0, TILE_SIZE);
        y = std::clamp(y, 0, TILE_SIZE);
        const auto key = getChunkKey(x, y);
        if (const auto it = elevationCache.find(key); it != elevationCache.end()) return it->second;
        // Distance to the actual water-tile boundary, rather than square rings.
        // A smooth beach profile avoids abrupt ledges and angular river banks.
        int distanceSquared = shoreRadius * shoreRadius;
        for (int dy = -shoreRadius; dy < shoreRadius; ++dy) {
            const int gapY = std::max({-dy - 1, dy, 0});
            if (gapY * gapY >= distanceSquared) continue;
            const auto row = shoreWaterRow(x - shoreRadius, y + dy);
            if (!row) continue;
            // The two tiles touching the vertex each have a horizontal gap of zero.
            const auto left = row & ((1u << shoreRadius) - 1u);
            const auto right = row >> shoreRadius;
            const int gapX = std::min(shoreRadius - static_cast<int>(std::bit_width(left)), std::countr_zero(right));
            distanceSquared = std::min(distanceSquared, gapX * gapX + gapY * gapY);
            if (distanceSquared == 0) return elevationCache.emplace(key, TerrainVertex{0.0f, 0.0f}).first->second;
        }
        // Broad contours become level terraces. The same contours smooth
        // out along trails, producing walkable ramps between plateaus.
        const auto field = perlinNoise.normalizedOctave2D_01(
            (x - 0.5) * 0.038 + 137.2, (y - 0.5) * 0.038 - 83.4, 2, 0.28);
        const float trail = trailAtVertex(x, y);
        const float transition = std::lerp(0.055f, 0.14f, trail);
        float terrace = 3.0f;
        for (const float level : {0.33f, 0.49f, 0.65f}) {
            const float band = std::clamp((static_cast<float>(field) - level) / transition + 0.5f, 0.0f, 1.0f);
            terrace += 11.0f * band * band * (3.0f - 2.0f * band);
        }
        // A quadratic shore cap keeps the first dry row close to water level.
        // Its slope stays constant after four tiles to avoid a second cliff.
        const float shoreDistance = std::sqrt(static_cast<float>(distanceSquared));
        const float shore = shoreDistance <= 4 ? 1.1f * distanceSquared
                                              : 17.6f + (shoreDistance - 4) * 9.2f;
        const float height = std::min(terrace, shore);
        return elevationCache.emplace(key, TerrainVertex{height, trail}).first->second;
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

    static constexpr float structureHalfHeight = 12.0f;

    void addStructureFootprint(SDL_FPoint foot, float halfWidth) {
        structures.push_back({foot, halfWidth});
    }

    void removeStructureFootprint(SDL_FPoint foot) {
        std::erase_if(structures, [foot](const auto& base) {
            return base.foot.x == foot.x && base.foot.y == foot.y;
        });
    }

    bool canOccupy(SDL_FPoint foot) {
        for (const auto& base : structures) {
            if (std::abs(base.foot.x - foot.x) < base.halfWidth
                && std::abs(base.foot.y - foot.y) < structureHalfHeight) return false;
        }
        // Water is traversable; a small foot collider keeps the body clear of rocks.
        for (const auto offset : {SDL_FPoint{0, 0}, {5, 0}, {-5, 0}, {0, 3}, {0, -3}}) {
            if (getBiomeAtWorld(foot.x + offset.x, foot.y + offset.y) == Biome::ROCK) return false;
        }
        return true;
    }
private:
    Selection selection{};
    struct StructureFootprint { SDL_FPoint foot; float halfWidth; };
    std::vector<StructureFootprint> structures;
    Biome (*terrainOverride)(int, int);
    siv::PerlinNoise perlinNoise;
    static constexpr int shoreRadius = 6;
    static_assert(TILE_CHUNK_SIZE >= 2 * shoreRadius && TILE_CHUNK_SIZE <= 32);
    struct Chunk {
        std::array<Biome, TILE_CHUNK_SIZE * TILE_CHUNK_SIZE> biomes;
        std::array<std::uint32_t, TILE_CHUNK_SIZE> waterRows{};
        std::array<std::uint32_t, TILE_CHUNK_SIZE> riverRows{};
    };
    std::unordered_map<std::uint32_t, Chunk> chunkCache;
    std::unordered_map<std::uint32_t, TerrainVertex> elevationCache;

    // The chunk key is the x-axis on the high 16 bits and the
    // y-axis on the low 16 bits
    static uint32_t getChunkKey(const int cx, const int cy) {
        return (cx << 16) | cy;
    }

    const Chunk& getChunk(int cx, int cy) {
        const auto key = getChunkKey(cx, cy);
        if (auto it = chunkCache.find(key); it != chunkCache.end()) return it->second;
        return chunkCache.emplace(key, generateChunk(cx, cy)).first->second;
    }

    std::uint32_t shoreWaterRow(int x, int y) {
        if (y < 0 || y >= TILE_SIZE) return 0;
        const int left = std::max(x, 0), right = std::min(x + 2 * shoreRadius, TILE_SIZE);
        if (left >= right) return 0;
        const int cx = left / TILE_CHUNK_SIZE, cy = y / TILE_CHUNK_SIZE;
        const int offset = left % TILE_CHUNK_SIZE, row = y % TILE_CHUNK_SIZE;
        auto bits = getChunk(cx, cy).waterRows[row] >> offset;
        if (right - left > TILE_CHUNK_SIZE - offset)
            bits |= getChunk(cx + 1, cy).waterRows[row] << (TILE_CHUNK_SIZE - offset);
        const auto mask = (1u << (right - left)) - 1u;
        return (bits & mask) << (left - x);
    }

    Chunk generateChunk(const int cx, const int cy) {
        Chunk chunk;
        const auto color = selection.selectionColor;
        const bool coldWorld = (color.r == SNOW.r && color.g == SNOW.g && color.b == SNOW.b)
                            || (color.r == ROCK.r && color.g == ROCK.g && color.b == ROCK.b);

        for (int ly = 0; ly < TILE_CHUNK_SIZE; ly++) {
            for (int lx = 0; lx < TILE_CHUNK_SIZE; lx++) {
                const int x = cx * TILE_CHUNK_SIZE + lx;
                const int y = cy * TILE_CHUNK_SIZE + ly;

                if (terrainOverride) {
                    const auto biome = terrainOverride(x, y);
                    chunk.biomes[ly * TILE_CHUNK_SIZE + lx] = biome;
                    if (isWaterBiome(biome)) chunk.waterRows[ly] |= 1u << lx;
                    continue;
                }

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
                    const double rNoise = riverNoiseAtTile(x, y);
                    const double riverDist = std::abs(rNoise - 0.5) * 2.0;

                    if (riverDist < 0.04) {
                        b = Biome::SHALLOW_WATER;
                        chunk.riverRows[ly] |= 1u << lx;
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
                if (coldWorld && (b == Biome::GRASS || b == Biome::FOREST || b == Biome::DIRT))
                    b = Biome::SNOW;
                chunk.biomes[ly * TILE_CHUNK_SIZE + lx] = b;
                if (isWaterBiome(b)) chunk.waterRows[ly] |= 1u << lx;
            }
        }
        return chunk;
    }
    static constexpr std::uint64_t SEED = 12345;
};
