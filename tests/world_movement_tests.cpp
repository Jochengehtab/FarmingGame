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

static void checkSmoothShore(SDL_Renderer* renderer, TileModel& world, SDL_FPoint dry, SDL_FPoint wet) {
    const float length = std::hypot(wet.x - dry.x, wet.y - dry.y);
    const SDL_FPoint direction{(wet.x - dry.x) / length, (wet.y - dry.y) / length};
    Player fine(renderer, &world), coarse(renderer, &world);
    check(place(fine, dry) && place(coarse, dry), "Place matching walkers for shoreline interpolation");
    int approachFrames = 0;
    for (; approachFrames < 120 && !fine.isEnteringWater(); ++approachFrames) {
        const auto before = fine.getVisualPosition();
        fine.handleJoystick(direction.x, direction.y);
        coarse.handleJoystick(direction.x, direction.y);
        fine.update(1.0 / 60.0);
        coarse.update(1.0 / 60.0);
        const auto after = fine.getVisualPosition();
        check(std::hypot(after.x - before.x, after.y - before.y) < 8.0f,
              "The first shore-crossing frame never teleports to the safe water position");
    }
    check(fine.isEnteringWater() && fine.isSwimming(), "Walking into the river starts the complete entry clip");
    check(world.fitsSurface(foot(fine), true), "The collision position remains safely inside water while rendering interpolates");
    check(std::hypot(fine.getVisualPosition().x - fine.getX(),
          fine.getVisualPosition().y - (fine.getY() - fine.getElevation())) > 2.0f,
          "Shore entry visibly traverses the gap instead of immediately drawing at the destination");
    for (int i = 0; i < 12; ++i) fine.update(0.01);
    coarse.update(0.12);
    check(fine.isEnteringWater() && coarse.isEnteringWater(), "Releasing input does not cut the entry clip short");
    check(std::hypot(fine.getVisualPosition().x - coarse.getVisualPosition().x,
          fine.getVisualPosition().y - coarse.getVisualPosition().y) < 0.08f,
          "Shore interpolation has the same result with fine and coarse frame times");
    fine.handleJoystick(-direction.x, -direction.y);
    fine.update(1.0 / 60.0);
    check(fine.isEnteringWater() && fine.isSwimming(), "Reversing input finishes the current entry before leaving again");
    for (int i = 0; i < 30; ++i) {
        const auto before = fine.getVisualPosition();
        fine.update(1.0 / 60.0);
        const auto after = fine.getVisualPosition();
        check(std::hypot(after.x - before.x, after.y - before.y) < 8.0f,
              "Entry finishes without a final position jump after releasing input");
    }
    check(!fine.isEnteringWater() && fine.isSwimming(), "Entry completes into normal swimming");
    check(std::abs(fine.getVisualPosition().x - fine.getX()) < 0.001f
          && std::abs(fine.getVisualPosition().y - (fine.getY() - fine.getElevation())) < 0.001f,
          "The visual and collision positions agree exactly after the shore clip");
    check(place(fine, dry), "Explicit repositioning clears any visual transition offset");
    check(std::abs(fine.getVisualPosition().x - fine.getX()) < 0.001f, "No stale smoothing offset survives repositioning");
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
    const auto rock = TileModel::tileToWorld(593, 1039);
    const auto beforeRock = TileModel::tileToWorld(592, 1039);
    const bool haveRock = world.getBiome(593, 1039) == Biome::ROCK
        && world.getBiome(592, 1039) != Biome::ROCK
        && !TileModel::isWaterBiome(world.getBiome(592, 1039));
    bool haveWater = false, haveLand = false, haveShore = false;
    // Use the actual generated map for water and dry-ground fixtures.
    for (int y = 8; y < 1024 && !(haveWater && haveLand && haveRock && haveShore); y += 4) {
        for (int x = 8; x < 1024 && !(haveWater && haveLand && haveRock && haveShore); x += 4) {
            const auto biome = world.getBiome(x, y);
            const auto position = TileModel::tileToWorld(static_cast<float>(x), static_cast<float>(y));
            // A floater needs room to drift. Check bank exits separately below.
            if (!haveWater && world.isRiverTile(x,y) && world.isRiverTile(x-1,y) &&
                world.isRiverTile(x+1,y) && world.isRiverTile(x,y-1) && world.isRiverTile(x,y+1)) {
                water = position;
                haveWater = true;
            }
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
    checkSmoothShore(renderer, world, shoreLand, shoreWater);
    const auto current = world.getCurrentAtWorld(water.x, water.y);
    check(std::abs(std::hypot(current.x, current.y) - TileModel::currentSpeed) < 0.01f,
          "The river fixture has a gentle current");
    TileModel repeated(Selection{});
    const auto sameCurrent = repeated.getCurrentAtWorld(water.x, water.y);
    check(current.x == sameCurrent.x && current.y == sameCurrent.y,
          "River direction is deterministic for the same world selection");
    check(place(player, water), "Place an idle floater in the river");
    player.update(0.5);
    const auto drift = foot(player);
    const float driftX = drift.x - water.x, driftY = drift.y - water.y;
    check(driftX * current.x + driftY * current.y > 0
          && std::abs(std::hypot(driftX, driftY) - 4.0f) < 0.03f,
          "An idle swimmer drifts slowly in the visible current direction");
    check(!player.isMoving() && player.isSwimming() && player.getWaterParticleCount() == 0,
          "Passive floating stays in the resting water pose without swimming splashes");
    check(place(player, water), "Reset floater for frame-rate comparison");
    for (int i = 0; i < 30; ++i) player.update(1.0 / 60.0);
    check(std::hypot(foot(player).x - drift.x, foot(player).y - drift.y) < 0.08f,
          "Current displacement is consistent across frame rates");
    player.update(20.0);
    check(world.canOccupy(foot(player))
          && player.isSwimming() == TileModel::isWaterBiome(world.getBiomeAtWorld(foot(player).x, foot(player).y)),
          "Long idle drift respects collisions and updates the water state at banks");
    bool driftedAshore = false;
    for (int y = 8; y < 128 && !driftedAshore; ++y) {
        for (int x = 8; x < 128 && !driftedAshore; ++x) {
            if (!TileModel::isWaterBiome(world.getBiome(x, y))) continue;
            const auto wet = TileModel::tileToWorld(x, y);
            for (const auto bank : {Point{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}}) {
                const auto biome = world.getBiome(bank.x, bank.y);
                if (biome == Biome::ROCK || TileModel::isWaterBiome(biome)) continue;
                const auto dry = TileModel::tileToWorld(bank.x, bank.y);
                const float d = std::hypot(dry.x - wet.x, dry.y - wet.y);
                const SDL_FPoint normal{(dry.x - wet.x) / d, (dry.y - wet.y) / d};
                const SDL_FPoint start{(wet.x + dry.x) * 0.5f - normal.x * 0.02f,
                                       (wet.y + dry.y) * 0.5f - normal.y * 0.02f};
                const auto flow = world.getCurrentAtWorld(start.x, start.y);
                const SDL_FPoint next{start.x + flow.x / 60.0f, start.y + flow.y / 60.0f};
                if (TileModel::isWaterBiome(world.getBiomeAtWorld(next.x, next.y))
                    || !world.canOccupy(next) || !place(player, start)) continue;
                for (int frame = 0; frame < 240 && player.isSwimming(); ++frame) {
                    const auto before = player.getVisualPosition();
                    player.update(1.0 / 60.0);
                    const auto after = player.getVisualPosition();
                    check(std::hypot(after.x - before.x, after.y - before.y) < 8.0f,
                          "A current-driven exit moves visually instead of snapping onto the bank");
                    check(world.fitsSurface(foot(player), player.isSwimming()),
                          "Drift never leaves a horizontal body overlapping a dry bank");
                }
                if (player.isSwimming()) continue;
                check(!player.isSwimming() && player.isLeavingWater(),
                      "Drifting into a traversable bank automatically starts the shore exit animation");
                check(!player.isMoving() && player.getWaterParticleCount() == 0,
                      "Automatic shore exit does not invent swimming strokes or splashes");
                player.jump();
                check(!player.isJumping(), "Jump input cannot interrupt the automatic shore climb");
                const auto landed = foot(player);
                for (int frame = 0; frame < 24; ++frame) {
                    const auto before = player.getVisualPosition();
                    player.update(1.0 / 60.0);
                    const auto after = player.getVisualPosition();
                    check(std::hypot(after.x - before.x, after.y - before.y) < 8.0f,
                          "Automatic exit finishes smoothly even without movement input");
                }
                check(!player.isLeavingWater() && !player.isSwimming()
                      && foot(player).x == landed.x && foot(player).y == landed.y,
                      "The exit animation finishes and the character stops safely on the bank");
                driftedAshore = true;
                break;
            }
        }
    }
    check(driftedAshore, "The generated river provides a current-driven shore exit fixture");
    constexpr std::array<SDL_FPoint, 8> headings{{
        {-1,0}, {1,0}, {0,-1}, {0,1}, {-1,-1}, {1,-1}, {-1,1}, {1,1},
    }};
    std::array<std::array<bool, 32 * 32>, headings.size() * 8> swimPixels{};
    auto* swimSurface = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32);
    check(swimSurface != nullptr, "Create a surface for checking the rendered swim poses");
    auto* swimRenderer = SDL_CreateSoftwareRenderer(swimSurface);
    check(swimRenderer != nullptr, "Create a renderer for the actual swimming pixels");
    for (std::size_t direction = 0; direction < headings.size(); ++direction) {
        CharacterAnimation swim(swimRenderer);
        swim.setSwimming(true);
        constexpr std::array<float, 8> phases{0.10f, 0.25f, 0.35f, 0.45f, 0.55f, 0.65f, 0.76f, 0.91f};
        float lastPhase = 0;
        for (int frame = 0; frame < 8; ++frame) {
            swim.update(0.1, headings[direction].x, headings[direction].y,
                        (phases[frame] - lastPhase) * CharacterAnimation::swimCycleDistance);
            lastPhase = phases[frame];
            SDL_SetRenderDrawColor(swimRenderer, 0, 0, 0, 0);
            SDL_RenderClear(swimRenderer);
            swim.render(swimRenderer, 0, 0, 1);
            SDL_RenderPresent(swimRenderer);
            int visible = 0;
            for (int y = 18; y < 30; ++y) for (int x = 0; x < 32; ++x) {
                Uint8 r, g, b, a;
                check(SDL_ReadSurfacePixel(swimSurface, x, y, &r, &g, &b, &a), "Read rendered swimming pixel");
                swimPixels[direction * 8 + frame][y * 32 + x] = a != 0;
                visible += a != 0;
            }
            check(visible > 0, "The swimming figure is visible above the water");
        }
    }
    SDL_DestroyRenderer(swimRenderer);
    SDL_DestroySurface(swimSurface);
    int resolvedBanks = 0;
    for (int y = 8; y < 128; y += 2) for (int x = 8; x < 128; x += 2) {
        if (!TileModel::isWaterBiome(world.getBiome(x, y))) continue;
        const auto wet = TileModel::tileToWorld(x, y);
        for (const auto neighbor : {Point{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}}) {
            if (TileModel::isWaterBiome(world.getBiome(neighbor.x, neighbor.y))) continue;
            const auto dry = TileModel::tileToWorld(neighbor.x, neighbor.y);
            const SDL_FPoint edge{wet.x * 0.51f + dry.x * 0.49f, wet.y * 0.51f + dry.y * 0.49f};
            if (!place(player, edge)) continue;
            check(world.fitsSurface(foot(player), player.isSwimming()),
                  "Partial water placements resolve completely into water or onto a solid bank");
            check(std::hypot(foot(player).x - edge.x, foot(player).y - edge.y) <= 48.01f,
                  "Shore resolution stays local rather than teleporting across the map");
            if (player.isSwimming() && resolvedBanks < 12) {
                for (const auto& pixels : swimPixels) {
                    for (int py = 18; py < 30; ++py) for (int px = 0; px < 32; ++px) {
                        if (!pixels[py * 32 + px]) continue;
                        const float wx = foot(player).x + px * 2 - 31;
                        const float wy = foot(player).y + py * 2 - 57;
                        check(TileModel::isWaterBiome(world.getBiomeAtWorld(wx, wy)),
                              "Actual swimming-body pixels stay over water in every pose and direction");
                    }
                }
            }
            ++resolvedBanks;
        }
    }
    check(resolvedBanks > 10, "Shore collider regression covers many bank orientations and corners");
    check(place(player, land), "Place idle character on dry ground");
    const auto dryFoot = foot(player);
    player.update(1.0);
    check(foot(player).x == dryFoot.x && foot(player).y == dryFoot.y
          && std::hypot(world.getCurrentAtWorld(land.x, land.y).x,
                        world.getCurrentAtWorld(land.x, land.y).y) == 0,
          "River currents never move a character on dry land");
    Selection coastalSelection{};
    coastalSelection.x = 2;
    TileModel coast(coastalSelection);
    Player lakeSwimmer(renderer, &coast);
    const auto lake = TileModel::tileToWorld(888, 952);
    const auto lakeFlow = coast.getCurrentAtWorld(lake.x, lake.y);
    check(TileModel::isWaterBiome(coast.getBiomeAtWorld(lake.x, lake.y))
          && lakeFlow.x == 0 && lakeFlow.y == 0 && place(lakeSwimmer, lake),
          "Low-lying lake/coastal water has no river current");
    lakeSwimmer.update(2.0);
    check(foot(lakeSwimmer).x == lake.x && foot(lakeSwimmer).y == lake.y,
          "Idle swimmers stay in place in calm water");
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

    check(place(player, shoreLand), "Place jumper on the dry bank");
    player.jump();
    check(player.isJumping(), "Start a jump towards the river");
    player.handleJoystick(-shoreX / shoreLength, -shoreY / shoreLength);
    player.update(0.25);
    check(player.isJumping() && !player.isSwimming() && player.getWaterParticleCount() == 0
          && TileModel::isWaterBiome(world.getBiomeAtWorld(foot(player).x, foot(player).y)),
          "Crossing above water does not splash before the jumper touches down");
    player.update(0.42);
    check(player.isJumping() && player.getWaterParticleCount() == 0,
          "Stopping input in midair still waits for actual water contact");
    check(player.update(0.04)==cue(Sound::Splash),"Splash instead of a dry landing on the contact frame");
    check(!player.isJumping() && player.isSwimming() && player.isDiving() && player.getWaterParticleCount() >= 10,
          "Water contact creates a radial splash and switches directly to the swimming entry");
    const auto landingParticles = player.getWaterParticleCount();
    check(!player.update(0.05),"Stay quiet while submerged");
    check(player.getWaterParticleCount() <= landingParticles,
          "The landing splash is emitted once, not once per swimming frame");
    const auto afterLanding = foot(player);
    player.handleJoystick(-shoreX / shoreLength, -shoreY / shoreLength);
    player.update(0.1);
    check(player.isSwimming() && std::abs(std::hypot(foot(player).x - afterLanding.x,
          foot(player).y - afterLanding.y) - 2.34f) < 0.04f,
          "The underwater phase stays steerable while slowing swimming briefly");
    player.update(1.0);
    check(player.getWaterParticleCount() == 0, "Landing spray and impact rings fade completely");
    check(!player.isDiving() && player.isSwimming(), "The character resurfaces into normal swimming");
    const auto resurfaced = foot(player);
    player.handleJoystick(-shoreX / shoreLength, -shoreY / shoreLength);
    player.update(0.1);
    check(std::abs(std::hypot(foot(player).x - resurfaced.x, foot(player).y - resurfaced.y) - 5.2f) < 0.04f,
          "Normal swimming speed returns after resurfacing");
    check(place(player, shoreLand), "Place jumper for a frame that spans the entire flight");
    player.jump();
    player.handleJoystick(-shoreX / shoreLength * 0.3f, -shoreY / shoreLength * 0.3f);
    check(player.update(0.85)==cue(Sound::Splash),"Detect the splash even across a whole jump");
    check(player.isSwimming() && player.getWaterParticleCount() >= 10,
          "A long frame spanning water contact still emits the landing splash");

    check(place(player, shoreWater), "Place swimmer for a real-time shore exit");
    for (int frame = 0; frame < 120 && player.isSwimming(); ++frame) {
        player.handleJoystick(shoreX / shoreLength, shoreY / shoreLength);
        player.update(1.0 / 60.0);
    }
    check(!player.isSwimming(), "Real-time movement reaches land");
    const auto climbStart = foot(player);
    player.handleJoystick(shoreX / shoreLength, shoreY / shoreLength);
    player.update(1.0 / 60.0);
    const float climbStep = std::hypot(foot(player).x - climbStart.x, foot(player).y - climbStart.y);
    check(climbStep > 0.0f && climbStep < 1.5f, "Climbing stays responsive without immediately reaching full walking speed");
    player.jump();
    check(!player.isJumping(), "Jump input does not skip the shore climb");
    player.update(0.4);
    check(!player.isMoving(), "Shore animation also settles when movement is released");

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
        // Water placements now start far enough inside the map for the whole body.
        // Hold again after reaching that collider's boundary, then verify it stops.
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
