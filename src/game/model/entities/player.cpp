#include "player.h"
#include "game/model/tile_model.h"
#include <algorithm>
#include <cmath>

Player::Player(SDL_Renderer* renderer, TileModel* terrain) : terrain(terrain), animation(renderer) {
    if (terrain) findSpawn();
}

bool Player::waterAtFoot() const {
    return terrain && TileModel::isWaterBiome(terrain->getBiomeAtWorld(x + footX, y + footY));
}

bool Player::findSurfacePosition(SDL_FPoint& foot, bool water) {
    if (terrain->fitsSurface(foot, water)) return true;
    SDL_FPoint best{};
    float bestDistance = 48.0f * 48.0f + 1.0f;
    for (int oy = -48; oy <= 48; oy += 2) {
        for (int ox = -48; ox <= 48; ox += 2) {
            const float distance = static_cast<float>(ox * ox + oy * oy);
            if (distance >= bestDistance) continue;
            const SDL_FPoint candidate{foot.x + ox, foot.y + oy};
            if (TileModel::isWaterBiome(terrain->getBiomeAtWorld(candidate.x, candidate.y)) != water
                || !terrain->fitsSurface(candidate, water) || !terrain->canOccupy(candidate)) continue;
            // Do not jump across a rock or a dry peninsula to another channel.
            const int steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(distance) / 2.0f)));
            bool clear = !terrain->crossesLedge(foot,candidate);
            for (int step = 1; step <= steps && clear; ++step) {
                const float t = static_cast<float>(step) / steps;
                const SDL_FPoint point{foot.x + ox * t, foot.y + oy * t};
                clear = terrain->canOccupy(point)
                    && (!water || TileModel::isWaterBiome(terrain->getBiomeAtWorld(point.x, point.y)));
            }
            if (clear) { best = candidate; bestDistance = distance; }
        }
    }
    if (bestDistance > 48.0f * 48.0f) return false;
    foot = best;
    return true;
}

bool Player::setPosition(float worldX, float worldY) {
    SDL_FPoint foot{worldX + footX, worldY + footY};
    if (terrain) {
        foot = TileModel::clampWorldFoot(foot);
        if (!terrain->canOccupy(foot)) return false;
        if (TileModel::isWaterBiome(terrain->getBiomeAtWorld(foot.x, foot.y))
            && !findSurfacePosition(foot, true) && !findSurfacePosition(foot, false)) return false;
    }
    x = foot.x - footX;
    y = foot.y - footY;
    if (terrain && terrain->fitsSurface(foot, false)) lastDryFoot = foot;
    inputX = inputY = 0.0f;
    shoreVisualActive = entrySplashPending = false;
    moving = false;
    swimming = waterAtFoot() && !animation.isJumping();
    animation.setSwimming(swimming);
    waterParticles.clear();
    return true;
}

void Player::findSpawn() {
    const auto start = TileModel::worldToTile(x + footX, y + footY);
    const int startX = static_cast<int>(std::floor(start.x + 0.5f));
    const int startY = static_cast<int>(std::floor(start.y + 0.5f));
    // Prefer nearby dry ground when entering a selected world.
    for (int radius = 0; radius <= 32; ++radius) {
        for (int ty = startY - radius; ty <= startY + radius; ++ty) {
            for (int tx = startX - radius; tx <= startX + radius; ++tx) {
                if (radius && std::abs(tx - startX) != radius && std::abs(ty - startY) != radius) continue;
                const auto biome = terrain->getBiome(tx, ty);
                if (biome == Biome::ROCK || TileModel::isWaterBiome(biome)) continue;
                const auto foot = TileModel::tileToWorld(static_cast<float>(tx), static_cast<float>(ty));
                if (setPosition(foot.x - footX, foot.y - footY)) return;
            }
        }
    }
    setPosition(x, y);
}

void Player::handleInput(const Keyboard& keyboard) {
    inputX = static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_RIGHT))
           - static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_LEFT));
    inputY = static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_DOWN))
           - static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_UP));
    const bool pressed = keyboard.isKeyPressed(SDL_SCANCODE_SPACE);
    if (pressed && !jumpHeld) jump();
    jumpHeld = pressed;
}

void Player::handleJoystick(float joyX, float joyY) {
    inputX += joyX;
    inputY += joyY;
}

void Player::moveToward(SDL_FPoint goal, double dt) {
    const auto foot = getFootPosition();
    const float dx = goal.x - foot.x, dy = goal.y - foot.y;
    const float divisor = std::max(std::hypot(dx, dy), static_cast<float>(dt) * speed);
    if (divisor > 0.01f) handleJoystick(dx / divisor, dy / divisor);
}

void Player::jump() {
    if (!waterAtFoot()) animation.jump();
}

SoundMask Player::update(const double dt) {
    SoundMask sounds=0;
    const auto previousSide=animation.contactSide();
    const bool airborne=animation.getJumpHeight()>0;
    // Combine keyboard and touch input, keeping diagonals at the same walking speed.
    const float length = std::hypot(inputX, inputY);
    const float divisor = std::max(1.0f, length);
    const float dx = inputX / divisor;
    const float dy = inputY / divisor;
    const float elapsed = static_cast<float>(std::max(0.0, dt));
    // Sample bends often enough for passive drift even on a long frame.
    const float maxStep = length <= 0.01f && waterAtFoot() ? 0.5f : 4.0f;
    const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::hypot(dx, dy) * speed, TileModel::currentSpeed) * elapsed / maxStep)));
    const float stepTime = elapsed / steps;
    float distance = 0.0f;
    SDL_FPoint driftExit{0, 0};
    for (int step = 0; step < steps; ++step) {
        waterParticles.update(stepTime);
        float moveSpeed = waterAtFoot() && !animation.isJumping() ? swimSpeed : speed;
        if (!waterAtFoot() && (swimming || animation.isLeavingWater())) {
            const float t = animation.isLeavingWater() ? animation.waterTransitionProgress() : 0.0f;
            const float eased = t * t * (3.0f - 2.0f * t);
            moveSpeed = 36.0f + (speed - 36.0f) * eased;
        }
        if (animation.isDiving()) moveSpeed *= 0.45f;
        const float beforeX = x, beforeY = y;
        auto tryMove = [&](float nextX, float nextY) {
            const SDL_FPoint previous{x + footX, y + footY};
            const SDL_FPoint requested{nextX - x, nextY - y};
            SDL_FPoint foot{nextX + footX, nextY + footY};
            if (terrain) foot = TileModel::clampWorldFoot(foot);
            if (terrain && (!terrain->canOccupy(foot) || terrain->crossesLedge(previous,foot))) return false;
            if (terrain && !animation.isJumping()) {
                const bool wet = TileModel::isWaterBiome(terrain->getBiomeAtWorld(foot.x, foot.y));
                if (wet && animation.isLeavingWater()) return false;
                bool adjusted = false;
                if (wet && !terrain->fitsSurface(foot, true)) {
                    if (shoreVisualActive && animation.isWaterTransitioning()) return false;
                    // Enter all the way into the channel, or climb onto the bank
                    // as soon as a swimming body touches land. No wading pose.
                    if (!findSurfacePosition(foot, !waterAtFoot())) return false;
                    adjusted = true;
                } else if (!wet && waterAtFoot()) {
                    if (shoreVisualActive && animation.isWaterTransitioning()) return false;
                    if (!findSurfacePosition(foot, false)) return false;
                    adjusted = true;
                }
                if ((foot.x - previous.x) * requested.x + (foot.y - previous.y) * requested.y < -0.001f) return false;
                if (adjusted) {
                    if (terrain->crossesLedge(previous,foot)) return false;
                    shoreStart = getShorePosition();
                    shoreVisualActive = true;
                }
            }
            x = foot.x - footX;
            y = foot.y - footY;
            if (terrain && terrain->fitsSurface(foot, false)) lastDryFoot = foot;
            return true;
        };
        // Small steps prevent tunnelling; separate axes allow sliding past obstacles.
        if (length > 0.01f && stepTime > 0.0f
            && !tryMove(x + dx * moveSpeed * stepTime, y + dy * moveSpeed * stepTime)) {
            tryMove(x + dx * moveSpeed * stepTime, y);
            tryMove(x, y + dy * moveSpeed * stepTime);
        }
        const float movedX = x - beforeX, movedY = y - beforeY;
        const float moved = std::hypot(movedX, movedY);
        distance += moved;
        if (waterAtFoot() && !animation.isJumping() && moved > 0.001f && !shoreVisualActive) {
            const int pose = animation.getFrameIndex();
            waterParticles.travel(moved, x + footX, y + footY - 4.0f,
                                  movedX / moved, movedY / moved, pose >= 17 && pose <= 20);
        } else {
            waterParticles.resetEmission();
        }
        // Passive floating does not play swimming strokes or produce active splashes.
        // A traversable bank ends the drift and starts the normal shore climb.
        if (length <= 0.01f && waterAtFoot() && !animation.isJumping()) {
            const auto current = terrain->getCurrentAtWorld(x + footX, y + footY);
            if (!tryMove(x + current.x * stepTime, y + current.y * stepTime)) {
                tryMove(x + current.x * stepTime, y);
                tryMove(x, y + current.y * stepTime);
            }
            if (!waterAtFoot()) driftExit = current;
        }
    }
    moving = distance > 0.001f;
    const bool driftedAshore = driftExit.x != 0 || driftExit.y != 0;
    const SDL_FPoint animationDirection = driftedAshore ? driftExit : SDL_FPoint{dx, dy};
    const bool enteringWater = !swimming && waterAtFoot() && !animation.isJumping();
    swimming = waterAtFoot() && !animation.isJumping();
    if (enteringWater && moving) entrySplashPending = true;
    if (!swimming && animation.isSwimming()) animation.exitOntoLand();
    else animation.setSwimming(swimming, moving || driftedAshore || animation.isWaterTransitioning());
    const bool wasJumping = animation.isJumping();
    animation.update(dt, animationDirection.x, animationDirection.y, distance);
    // Splash at surface contact, before the dry-ground landing pose can linger.
    const bool landedInWater = wasJumping && waterAtFoot()
        && (animation.isLanding() || !animation.isJumping());
    if (landedInWater) {
        SDL_FPoint landing{x + footX, y + footY};
        if (!findSurfacePosition(landing, true) && !findSurfacePosition(landing, false)) landing = lastDryFoot;
        shoreStart = getShorePosition();
        shoreVisualActive = true;
        x = landing.x - footX;
        y = landing.y - footY;
    }
    if (landedInWater && waterAtFoot() && terrain->fitsSurface({x + footX, y + footY}, true)) {
        animation.diveIntoWater();
        const auto contact = getShorePosition();
        sounds|=cue(Sound::Splash);
        waterParticles.landInWater(contact.x + footX, contact.y + footY - 4.0f, dx, dy);
        entrySplashPending = false;
    }
    swimming = waterAtFoot() && !animation.isJumping();
    if (!swimming && animation.isSwimming()) animation.exitOntoLand();
    else animation.setSwimming(swimming, moving || driftedAshore || animation.isWaterTransitioning());
    if (entrySplashPending) {
        const auto contact = getShorePosition();
        if (!swimming) entrySplashPending = false;
        else if (TileModel::isWaterBiome(terrain->getBiomeAtWorld(contact.x + footX, contact.y + footY))) {
            sounds|=cue(Sound::Splash);
            waterParticles.enterWater(contact.x + footX, contact.y + footY - 4.0f, dx, dy);
            entrySplashPending = false;
        }
    }
    if (!animation.isWaterTransitioning()) shoreVisualActive = false;
    inputX = inputY = 0.0f;
    if (!airborne && animation.getJumpHeight()>0) sounds|=cue(Sound::Jump);
    if (airborne && !animation.getJumpHeight() && !swimming) sounds|=cue(Sound::Land);
    const auto side=animation.contactSide();
    if (moving && side>=0 && side!=previousSide && !sounds) sounds|=cue(swimming ? Sound::Swim : Sound::Step);
    return sounds;
}

SDL_FPoint Player::getShorePosition() const {
    if (!shoreVisualActive || !animation.isWaterTransitioning()) return {x, y};
    // Arrive before the final horizontal swim pose, then let the clip settle.
    const float t = std::min(1.0f, animation.waterTransitionProgress() / (animation.isDiving() ? 0.70f : 0.75f));
    const float eased = t * t * (3.0f - 2.0f * t);
    return {shoreStart.x + (x - shoreStart.x) * eased, shoreStart.y + (y - shoreStart.y) * eased};
}

SDL_FPoint Player::getVisualPosition() const {
    auto position = getShorePosition();
    if (terrain) position.y -= terrain->getElevationAtWorld(position.x + footX, position.y + footY);
    return position;
}

float Player::getElevation() const {
    return terrain ? terrain->getElevationAtWorld(x + footX, y + footY) : 0.0f;
}

void Player::render(SDL_Renderer* renderer, const float zoom, const float offsetX, const float offsetY, int level,
                    SpriteSequence::Cell* body) const {
    if (!body) waterParticles.render(renderer, zoom, offsetX, offsetY, false);
    const auto visual = getVisualPosition();
    animation.render(renderer, visual.x * zoom + offsetX, visual.y * zoom + offsetY, 2.0f * zoom,0,0,level,false,body);
    if (!body) waterParticles.render(renderer, zoom, offsetX, offsetY, true);
}
