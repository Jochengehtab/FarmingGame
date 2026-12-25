#include "tile_model.h"
#include <random>

TileModel::TileModel(const Selection& selection, Biome (*terrainOverride)(int, int))
    : terrainOverride(terrainOverride) {
    this->selection = selection;
    perlinNoise = siv::PerlinNoise{std::mt19937_64{terrainSeed()}};
}

std::uint64_t TileModel::terrainSeed() const {
    return selection.regionId();
}

bool TileModel::crossesStructure(SDL_FPoint from, SDL_FPoint to) const {
    // A long ray sampled at regular intervals can miss the corner that
    // blocks the very next movement step. Test the entire open footprint.
    for (const auto& base : structures) {
        const float dx=base.halfWidth-.01f, dy=structureHalfHeight-.01f;
        const SDL_FRect bounds{base.foot.x-dx,base.foot.y-dy,2*dx,2*dy};
        auto a=from,b=to;
        if (SDL_GetRectAndLineIntersectionFloat(&bounds,&a.x,&a.y,&b.x,&b.y)) return true;
    }
    return false;
}

SDL_FPoint TileModel::groundAtProjection(SDL_FPoint point) {
    // A terrace rises less than half a tile, so projected depth stays monotonic.
    // Invert the same triangle surface used for movement and rendering.
    float low = 0, high = maxElevation;
    for (int i = 0; i < 16; ++i) {
        const float offset = (low + high) * 0.5f;
        const float height = getElevationAtWorld(point.x, point.y + offset);
        if (height == offset) break;
        if (height > offset) low = offset;
        else high = offset;
    }
    point.y += getElevationAtWorld(point.x, point.y + (low + high) * 0.5f);
    return point;
}

TileModel::TerrainVertex TileModel::generateVertex(int x, int y) {
    const int distanceSquared = shoreDistanceSquared(x, y);
    if (distanceSquared == 0) return {0.0f, 0.0f};
    // Broad contours become level terraces. The same contours smooth
    // out along trails, producing walkable ramps between plateaus.
    const auto field = perlinNoise.normalizedOctave2D_01(
        (x - 0.5) * 0.038 + 137.2, (y - 0.5) * 0.038 - 83.4, 2, 0.28);
    const float trail = trailAtVertex(x, y);
    const float transition = std::lerp(0.038f, 0.15f, trail);
    float terrace = lowland;
    for (const float level : {0.32f, 0.44f, 0.56f, 0.68f}) {
        const float band = std::clamp((static_cast<float>(field) - level) / transition + 0.5f, 0.0f, 1.0f);
        terrace += terraceRise * band * band * (3.0f - 2.0f * band);
    }
    // A quadratic shore cap keeps the first dry row close to water level.
    // Its slope stays constant after four tiles to avoid a second cliff.
    const float shoreDistance = std::sqrt(static_cast<float>(distanceSquared));
    const float shore = shoreDistance <= 4 ? 1.1f * distanceSquared
                                          : 17.6f + (shoreDistance - 4) * 11.0f;
    const float height = std::min(terrace, shore);
    // The continuous riverbank is soil. Expose rock where a terrace actually emerges.
    const float exposure = std::clamp((shore - terrace + 4.0f) / 8.0f, 0.22f, 1.0f);
    return {height, trail, distanceSquared == shoreRadius * shoreRadius ? 1.0f : exposure};
}

int TileModel::shoreDistanceSquared(int x, int y) {
    const int left = std::max(x - shoreRadius, 0), right = std::min(x + shoreRadius, TILE_SIZE);
    const int top = std::max(y - shoreRadius, 0), bottom = std::min(y + shoreRadius, TILE_SIZE);
    const int cx = left / TILE_CHUNK_SIZE, offset = left % TILE_CHUNK_SIZE;
    const bool spansChunks = right - left > TILE_CHUNK_SIZE - offset;
    const auto mask = (1u << (right - left)) - 1u;
    const auto pack = [&](std::uint32_t west, std::uint32_t east) {
        auto bits = west >> offset;
        if (spansChunks) bits |= east << (TILE_CHUNK_SIZE - offset);
        return (bits & mask) << (left - (x - shoreRadius));
    };

    // Resolve chunk references once and skip dry columns before scanning rows.
    int distance = shoreRadius * shoreRadius;
    for (int cy = top / TILE_CHUNK_SIZE; cy <= (bottom - 1) / TILE_CHUNK_SIZE; ++cy) {
        const auto& west = getChunk(cx, cy);
        const auto* east = spansChunks ? &getChunk(cx + 1, cy) : nullptr;
        if (!pack(west.waterColumns, east ? east->waterColumns : 0)) continue;
        const int origin = cy * TILE_CHUNK_SIZE;
        for (int iy = std::max(top, origin); iy < std::min(bottom, origin + TILE_CHUNK_SIZE); ++iy) {
            const int gapY = std::max({y - iy - 1, iy - y, 0});
            if (gapY * gapY >= distance) continue;
            const int row = iy - origin;
            const auto bits = pack(west.waterRows[row], east ? east->waterRows[row] : 0);
            if (!bits) continue;
            const int gapX = std::min(shoreRadius - static_cast<int>(std::bit_width(bits & ((1u << shoreRadius) - 1u))),
                                      std::countr_zero(bits >> shoreRadius));
            distance = std::min(distance, gapX * gapX + gapY * gapY);
            if (distance == 0) return 0;
        }
    }
    return distance;
}

TileModel::Chunk TileModel::generateChunk(int cx, int cy) {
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
        chunk.waterColumns |= chunk.waterRows[ly];
    }
    return chunk;
}
