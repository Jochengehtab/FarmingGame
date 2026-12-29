#pragma once
#include <algorithm>
#include <array>
#include <span>
#include <bit>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iosfwd>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "engine/utils/PerlinNoise.hpp"
#include "game/core/types.h"

class TileModel {
public:
    TileModel(const Selection &selection, Biome (*terrainOverride)(int, int) = nullptr);
    std::uint64_t terrainSeed() const;

    Biome getBiome(const int x, const int y) {
        if (x < 0 || y < 0 || x >= TILE_SIZE || y >= TILE_SIZE) return Biome::ROCK;
        const auto& chunk = getChunk(x / TILE_CHUNK_SIZE, y / TILE_CHUNK_SIZE);
        return chunk.biomes[(y % TILE_CHUNK_SIZE) * TILE_CHUNK_SIZE + x % TILE_CHUNK_SIZE];
    }

    bool nearWater(int x,int y) {
        return shoreDistanceSquared(x,y)<shoreRadius*shoreRadius;
    }

    bool isRiverTile(int x, int y) {
        if (x < 0 || y < 0 || x >= TILE_SIZE || y >= TILE_SIZE) return false;
        const auto& chunk = getChunk(x / TILE_CHUNK_SIZE, y / TILE_CHUNK_SIZE);
        return (chunk.riverRows[y % TILE_CHUNK_SIZE] & (1u << (x % TILE_CHUNK_SIZE))) != 0;
    }

    // A tile supplies a stable identity even when its tree is outside every cached view.
    struct Tree {
        // The size matches both the atlas cell and the world footprint.
        enum Size { Small=32, Medium=48, Large=64 };
        int id, art;
        SDL_FPoint foot;
        Size size=Medium;
        // The medium oak leaves four clear rows below its roots, all others two.
        int height() const { return size-(size==Medium && art%6==4 ? 4 : 2); }
    };
    static constexpr int treeHits=3;
    std::optional<Tree> tree(int id);
    std::optional<Tree> treeIn(SDL_FPoint center,float halfWidth,float halfHeight);
    void reserveTrees(SDL_FPoint center,float halfWidth,float halfHeight);
    bool felled(int id) const;
    bool chop(int id);
    void writeTrees(std::ostream& out) const;
    bool readTrees(std::istream& in);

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

    bool isWaterAt(SDL_FPoint point) { return isWaterBiome(getBiomeAtWorld(point.x,point.y)); }

    // Ground contact of both feet on land, or the whole horizontal torso in water.
    // Exact diamond/rectangle overlap also catches tiny bank corners between samples.
    bool fitsSurface(SDL_FPoint foot, bool water) {
        const float halfWidth = water ? 26.0f : 22.0f;
        const float halfHeight = water ? 12.0f : 4.0f;
        foot.y -= water ? 10.0f : 2.0f;
        return fitsSurfaceRect(foot,halfWidth,halfHeight,water);
    }

    bool fitsSurfaceRect(SDL_FPoint foot, float halfWidth, float halfHeight, bool water = false) {
        const float centerY = foot.y;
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

    static constexpr float lowland = 4.0f;
    static constexpr float terraceRise = 14.0f;
    static constexpr float maxElevation = lowland + 4 * terraceRise;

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
    struct TerrainVertex { float height; float trail; float exposure = 0.0f; };

    float getElevationAtVertex(int x, int y) { return terrainAtVertex(x, y).height; }

    TerrainVertex terrainAtVertex(int x, int y) {
        x = std::clamp(x, 0, TILE_SIZE);
        y = std::clamp(y, 0, TILE_SIZE);
        auto& vertex = elevationVertex(x, y);
        if (vertex.height >= 0.0f) return vertex;
        return vertex = generateVertex(x, y);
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

    SDL_FPoint groundAtProjection(SDL_FPoint point);

    static constexpr float structureHalfHeight = 12.0f;

    void addStructureFootprint(SDL_FPoint foot, float halfWidth) {
        structures.push_back({foot, halfWidth});
        ++routeRevision;
    }

    void removeStructureFootprint(SDL_FPoint foot) {
        if (std::erase_if(structures, [foot](const auto& base) {
            return base.foot.x == foot.x && base.foot.y == foot.y;
        })) ++routeRevision;
    }

    bool crossesStructure(SDL_FPoint from, SDL_FPoint to) const;
    void levelVillages(std::span<const SDL_FPoint> halls);
    int terrace(int x,int y);
    // Each tile owns its two forward edges. Bits 1 and 2 lead to +x and +y.
    struct Stair {
        int x,y,bit;
        int nextX() const { return x+(bit==1); }
        int nextY() const { return y+(bit==2); }
        SDL_FPoint center() const { return tileToWorld(x+(bit==1?.5f:0),y+(bit==2?.5f:0)); }
        bool operator==(const Stair&) const = default;
    };
    Uint8 stairsAt(int x,int y);
    std::optional<Stair> stairNear(SDL_FPoint projected);
    bool canBuildStair(Stair s);
    bool buildStair(Stair s);
    std::span<const Stair> builtStairs() const { return additions; }
    void writeStairs(std::ostream& out) const;
    bool readStairs(std::istream& in);
    bool coversStairs(SDL_FPoint foot,float halfWidth);
    bool crossesLedge(SDL_FPoint from,SDL_FPoint to);
    bool clearRay(SDL_FPoint from,SDL_FPoint to,bool allowWater);
    bool openStep(int x,int y,int u,int v,bool allowWater);

    bool canOccupy(SDL_FPoint foot) {
        for (const auto& base : structures) {
            if (std::abs(base.foot.x - foot.x) < base.halfWidth
                && std::abs(base.foot.y - foot.y) < structureHalfHeight) return false;
        }
        // Water is traversable; a small foot collider keeps the body clear of rocks.
        for (const auto offset : footSamples) {
            if (getBiomeAtWorld(foot.x + offset.x, foot.y + offset.y) == Biome::ROCK) return false;
        }
        return true;
    }
private:
    static constexpr SDL_FPoint footSamples[]{{0,0},{5,0},{-5,0},{0,3},{0,-3}};
    Selection selection{};
    std::unordered_set<int> clearings;
    std::unordered_map<int,int> cuts;
    std::vector<Stair> additions;
    bool stairEdge(Stair s);
    struct StructureFootprint { SDL_FPoint foot; float halfWidth; };
    std::vector<StructureFootprint> structures;
    std::uint64_t routeRevision=0;
    struct VillageSite { int x,y,level; bool spacious; };
    std::vector<VillageSite> villages;
    Biome (*terrainOverride)(int, int);
    siv::PerlinNoise perlinNoise;
    static constexpr int shoreRadius = 8;
    static_assert(TILE_CHUNK_SIZE >= 2 * shoreRadius && TILE_CHUNK_SIZE <= 32);
    static constexpr int chunkColumns = TILE_SIZE / TILE_CHUNK_SIZE + 1;
    static constexpr int chunkArea = TILE_CHUNK_SIZE * TILE_CHUNK_SIZE;
    static constexpr int stairBlock=16;
    static_assert(TILE_CHUNK_SIZE%stairBlock==0);
    struct Chunk {
        std::array<Uint8,chunkArea> levels{},stairs{};
        bool levelsReady=false;
        std::uint64_t routeRevision=0;
        std::array<Uint16,chunkArea> steps{};
        std::array<bool,chunkArea/(stairBlock*stairBlock)> stairBlocks{};
        std::array<Biome, chunkArea> biomes;
        std::array<std::uint32_t, TILE_CHUNK_SIZE> waterRows{};
        std::array<std::uint32_t, TILE_CHUNK_SIZE> riverRows{};
        std::uint32_t waterColumns = 0;
    };
    // The grids store one-based indices. Chunk storage is allocated on demand.
    std::array<int, chunkColumns * chunkColumns> biomeSlots{}, elevationSlots{};
    std::deque<Chunk> chunkCache;
    std::deque<std::array<TerrainVertex, chunkArea>> elevationCache;

    TerrainVertex& elevationVertex(int x, int y) {
        int& slot = elevationSlots[(y / TILE_CHUNK_SIZE) * chunkColumns + x / TILE_CHUNK_SIZE];
        if (!slot) {
            elevationCache.emplace_back().fill({-1.0f, 0.0f});
            slot = static_cast<int>(elevationCache.size());
        }
        return elevationCache[slot - 1][(y % TILE_CHUNK_SIZE) * TILE_CHUNK_SIZE + x % TILE_CHUNK_SIZE];
    }

    void generateTerraces(Chunk& chunk,int cx,int cy);
    void generateStairs(Chunk& chunk,int x0,int y0);

    Chunk& getChunk(int cx, int cy) {
        int& slot = biomeSlots[cy * chunkColumns + cx];
        if (!slot) {
            chunkCache.push_back(generateChunk(cx, cy));
            slot = static_cast<int>(chunkCache.size());
        }
        return chunkCache[slot - 1];
    }

    TerrainVertex generateVertex(int x, int y);
    int shoreDistanceSquared(int x, int y);

    Chunk generateChunk(int cx, int cy);
    static constexpr std::uint64_t SEED = 12345;
};
