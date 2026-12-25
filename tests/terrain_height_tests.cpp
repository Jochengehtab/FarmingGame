#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "game/model/tile_model.h"
#include "game/model/entities/player.h"

static void checkHeight(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

void checkTerrainHeights(SDL_Renderer* renderer) {
    TileModel world(Selection{}), repeated(Selection{});
    float minimum = TileModel::maxElevation, maximum = 0.0f;
    bool sampledWater = false, sampledLand = false, sampledRaisedSeam = false, sampledLedge = false;
    std::array<bool, 5> plateaus{};
    for (int y = 0; y <= 96; y += 3) {
        for (int x = 0; x <= 96; x += 3) {
            const float h = world.getElevationAtVertex(x, y);
            minimum = std::min(minimum, h);
            maximum = std::max(maximum, h);
            checkHeight(h >= 0 && h <= TileModel::maxElevation, "Height map stays within the bounded relief range");
            checkHeight(h == repeated.getElevationAtVertex(x, y), "The same selection reproduces exactly the same height map");
            const float stepX = std::abs(h - world.getElevationAtVertex(x + 1, y));
            const float stepY = std::abs(h - world.getElevationAtVertex(x, y + 1));
            checkHeight(stepX < 16 && stepY < 16, "Terrace edges retain valid isometric triangles");
            sampledLedge |= stepX > 7 || stepY > 7;
            if (stepX == 0 && stepY == 0) {
                for (std::size_t i = 0; i < plateaus.size(); ++i)
                    if (h == TileModel::lowland + i * TileModel::terraceRise) plateaus[i] = true;
            }
            // Screen-space clicks must still land on the rendered point on
            // both sides of the diagonal, including terraces above the old cap.
            for (float dx : {-0.33f, 0.33f}) {
                const auto foot = TileModel::tileToWorld(x + dx, static_cast<float>(y));
                const auto picked = world.groundAtProjection({foot.x, foot.y - world.getElevationAtWorld(foot.x, foot.y)});
                checkHeight(std::abs(picked.y - foot.y) < 0.01f, "Projected orders and foundations follow the relief");
            }
            if (TileModel::isWaterBiome(world.getBiome(x, y))) {
                sampledWater = true;
                checkHeight(h == 0 && world.getElevationAtVertex(x + 1, y) == 0
                    && world.getElevationAtVertex(x, y + 1) == 0
                    && world.getElevationAtVertex(x + 1, y + 1) == 0,
                    "Every water diamond has four level surface vertices");
                for (const auto bank : {Point{x - 1, y}, {x + 2, y + 1}, {x, y - 1}, {x + 1, y + 2}}) {
                    checkHeight(world.getElevationAtVertex(bank.x, bank.y) < 2.0f,
                                "The first step away from water forms a gentle beach, not a cliff");
                }
                const auto wet = TileModel::tileToWorld(x + 0.2f, y - 0.2f);
                checkHeight(world.getElevationAtWorld(wet.x, wet.y) == 0, "Swimmers and water particles remain at water level");
            }
        }
    }
    checkHeight(sampledLedge && std::all_of(plateaus.begin(), plateaus.end(), [](bool found){return found;}),
                "The seeded map includes ledges and all five flat terraces");
    checkHeight(sampledWater && maximum - minimum > 12, "Visible relief exists alongside flat rivers and lakes");
    for (int y = 2; y < 64; y += 2) {
        const auto left = TileModel::tileToWorld(31.5f - 0.0001f, y + 0.25f);
        const auto right = TileModel::tileToWorld(31.5f + 0.0001f, y + 0.25f);
        const float a = world.getElevationAtWorld(left.x, left.y);
        const float b = world.getElevationAtWorld(right.x, right.y);
        checkHeight(std::abs(a - b) < 0.01f, "Shared height vertices remain seamless across chunk borders");
        sampledRaisedSeam |= a > 0.1f;
    }
    checkHeight(sampledRaisedSeam, "Chunk seam checks include raised dry terrain");

    // A triangle's centroid must have the mean vertex height. Test both rendered
    // triangles, including a non-planar quad where bilinear sampling would differ.
    for (int y = 4; y < 80 && !sampledLand; ++y) {
        for (int x = 4; x < 80 && !sampledLand; ++x) {
            if (world.getBiome(x, y) == Biome::ROCK || TileModel::isWaterBiome(world.getBiome(x, y))) continue;
            const std::array<float, 4> heights{world.getElevationAtVertex(x, y), world.getElevationAtVertex(x + 1, y),
                world.getElevationAtVertex(x + 1, y + 1), world.getElevationAtVertex(x, y + 1)};
            if (std::abs(heights[0] + heights[2] - heights[1] - heights[3]) < 0.02f) continue;
            const auto a = TileModel::tileToWorld(x + 1.0f / 6, y - 1.0f / 6);
            const auto b = TileModel::tileToWorld(x - 1.0f / 6, y + 1.0f / 6);
            checkHeight(std::abs(world.getElevationAtWorld(a.x, a.y) - (heights[0] + heights[1] + heights[2]) / 3) < 0.001f,
                        "Player height matches the renderer's first triangle");
            checkHeight(std::abs(world.getElevationAtWorld(b.x, b.y) - (heights[0] + heights[2] + heights[3]) / 3) < 0.001f,
                        "Player height matches the renderer's second triangle");
            Player player(renderer, &world);
            checkHeight(player.setPosition(a.x - 32, a.y - 58), "Place the character on a raised slope");
            checkHeight(std::abs(player.getElevation() - world.getElevationAtWorld(a.x, a.y)) < 0.001f,
                        "Character rendering uses the height directly beneath its feet");
            sampledLand = true;
        }
    }
    checkHeight(sampledLand, "Triangle and character placement checks cover a non-planar land tile");
    Selection winterSelection{};
    winterSelection.selectionColor = {SNOW.r, SNOW.g, SNOW.b, SNOW.a};
    TileModel winter(winterSelection);
    int snowTiles = 0;
    for (int y = 4; y < 32; y += 3)
        for (int x = 4; x < 32; x += 3)
            snowTiles += winter.getBiome(x,y) == Biome::SNOW;
    checkHeight(snowTiles > 40, "Snow selections generate snowy terrain on the dry ground");

    std::puts("Seeded terraces, flat water, chunk seams and matching character elevation passed.");
}
