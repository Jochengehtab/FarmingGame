#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "game/model/entities/player.h"
#include "game/model/tile_model.h"

static void check(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static SDL_FPoint foot(const Player& player) {
    return {player.getX() + 32.0f, player.getY() + 58.0f};
}

static bool place(Player& player, SDL_FPoint position) {
    return player.setPosition(position.x - 32.0f, position.y - 58.0f);
}

void checkWorldMovement(SDL_Renderer* renderer) {
    WaterParticles fineSplashes, coarseSplashes;
    fineSplashes.travel(8, 0, 0, 1, 0);
    coarseSplashes.travel(8, 0, 0, 1, 0);
    for (int i = 0; i < 50; ++i) fineSplashes.update(0.01f);
    coarseSplashes.update(0.5f);
    check(fineSplashes.activeCount() == coarseSplashes.activeCount(), "Drop impacts carry time consistently across frame sizes");
    coarseSplashes.update(0.8f);
    check(coarseSplashes.activeCount() == 0, "Drops, foam and impact ripples all settle after stopping");

    TileModel world(Selection{});
    Player player(renderer, &world);
    check(!player.isSwimming(), "Entering a world prefers nearby dry ground");
    check(world.getBiome(-1, 0) == Biome::ROCK && world.getBiome(TILE_SIZE, 0) == Biome::ROCK,
          "Out-of-range terrain queries are safely blocked");

    SDL_FPoint water{}, land{}, shoreWater{}, shoreLand{};
    // A rare rock/land boundary in the fixed zero-seed world (well outside the
    // near-origin search region); keep the real terrain generator in these tests.
    const auto rock = TileModel::tileToWorld(4056, 724);
    const auto beforeRock = TileModel::tileToWorld(4055, 724);
    const bool haveRock = world.getBiome(4056, 724) == Biome::ROCK
        && world.getBiome(4055, 724) != Biome::ROCK
        && !TileModel::isWaterBiome(world.getBiome(4055, 724));
    bool haveWater = false, haveLand = false, haveShore = false;
    // Use the actual generated map for water and dry-ground fixtures.
    for (int y = 8; y < 1024 && !(haveWater && haveLand && haveRock && haveShore); y += 4) {
        for (int x = 8; x < 1024 && !(haveWater && haveLand && haveRock && haveShore); x += 4) {
            const auto biome = world.getBiome(x, y);
            const auto position = TileModel::tileToWorld(static_cast<float>(x), static_cast<float>(y));
            if (!haveWater && TileModel::isWaterBiome(biome)) { water = position; haveWater = true; }
            if (!haveLand && biome != Biome::ROCK && !TileModel::isWaterBiome(biome)) { land = position; haveLand = true; }
            if (!haveShore && TileModel::isWaterBiome(biome)) {
                for (const auto neighbor : {Point{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}}) {
                    const auto other = world.getBiome(neighbor.x, neighbor.y);
                    if (other == Biome::ROCK || TileModel::isWaterBiome(other)) continue;
                    shoreWater = position;
                    shoreLand = TileModel::tileToWorld(static_cast<float>(neighbor.x), static_cast<float>(neighbor.y));
                    haveShore = true;
                    break;
                }
            }

        }
    }
    check(haveWater && haveLand && haveRock && haveShore, "Generated terrain contains the required water/land/rock fixtures");
    check(place(player, water) && player.isSwimming(), "Water is traversable and activates swimming");
    player.update(1.0);
    check(!player.isMoving() && player.getWaterParticleCount() == 0, "Standing in water creates no splashes");
    player.jump();
    check(!player.isJumping(), "Water disables jumping");
    const float wetX = player.getX();
    player.handleJoystick(1, 0);
    player.update(0.2);
    const float wetDistance = player.getX() - wetX;
    check(player.isSwimming() && player.isMoving(), "Moving through water stays in swimming mode");
    check(std::abs(wetDistance - 10.4f) < 0.04f, "Swimming uses the slower water movement speed");
    check(player.getWaterParticleCount() > 0, "Actual movement in water emits pixel splashes");
    player.update(0.8);
    check(!player.isMoving() && player.getWaterParticleCount() == 0, "Stopping emission lets the old splashes expire");

    check(place(player, land) && !player.isSwimming(), "Dry ground restores walking");
    const float dryX = player.getX();
    player.handleJoystick(1, 0);
    player.update(0.2);
    check(player.getX() - dryX > wetDistance && player.getWaterParticleCount() == 0,
          "Walking is faster and creates no water particles");
    const float shoreX = shoreLand.x - shoreWater.x;
    const float shoreY = shoreLand.y - shoreWater.y;
    const float shoreLength = std::hypot(shoreX, shoreY);
    check(place(player, shoreWater), "Place swimmer beside a shore");
    player.handleJoystick(shoreX / shoreLength, shoreY / shoreLength);
    player.update(0.5);
    check(!player.isSwimming(), "Crossing a shore while moving restores walking");
    check(place(player, shoreLand), "Place walker beside water");
    player.handleJoystick(-shoreX / shoreLength, -shoreY / shoreLength);
    player.update(0.5);
    check(player.isSwimming() && player.getWaterParticleCount() > 0,
          "Walking into water activates swimming and movement splashes automatically");

    check(place(player, beforeRock), "Rock approach is traversable");
    const auto before = foot(player);
    check(!place(player, rock) && foot(player).x == before.x, "Cannot place a player inside rocks");
    player.handleJoystick(2, 1);
    player.update(0.32);
    const auto blockedFoot = foot(player);
    check(world.getBiomeAtWorld(blockedFoot.x, blockedFoot.y) != Biome::ROCK,
          "Movement substeps cannot tunnel into a rock tile");

    const SDL_FPoint outward[] = {{-2, -1}, {2, 1}, {2, -1}, {-2, 1}};
    for (int side = 0; side < 4; ++side) {
        bool placed = false;
        for (int along = 8; along < 64 && !placed; ++along) {
            const float edge = (side % 2 == 0) ? -0.28f : TILE_SIZE - 0.72f;
            const auto position = side < 2 ? TileModel::tileToWorld(edge, static_cast<float>(along))
                                          : TileModel::tileToWorld(static_cast<float>(along), edge);
            placed = place(player, position);
        }
        check(placed, "Find a traversable position on each map edge");
        player.handleJoystick(outward[side].x, outward[side].y);
        player.update(1.0);
        const auto point = foot(player);
        const auto tile = TileModel::worldToTile(point.x, point.y);
        check(tile.x >= -0.281f && tile.y >= -0.281f
              && tile.x <= TILE_SIZE - 0.719f && tile.y <= TILE_SIZE - 0.719f,
              "All four isometric world edges keep the foot collider inside");
        check(!player.isMoving() && player.getWaterParticleCount() == 0,
              "Pressing against the world border does not animate movement or emit splashes");
    }
    std::puts("World boundaries, rock collisions, swimming and movement-only water particles passed.");
}
