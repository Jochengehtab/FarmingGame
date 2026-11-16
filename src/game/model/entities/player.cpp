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

bool Player::setPosition(float worldX, float worldY) {
    SDL_FPoint foot{worldX + footX, worldY + footY};
    if (terrain) {
        foot = TileModel::clampWorldFoot(foot);
        if (!terrain->canOccupy(foot)) return false;
    }
    x = foot.x - footX;
    y = foot.y - footY;
    inputX = inputY = 0.0f;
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
    inputX = static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_D) || keyboard.isKeyPressed(SDL_SCANCODE_RIGHT))
           - static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_A) || keyboard.isKeyPressed(SDL_SCANCODE_LEFT));
    inputY = static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_S) || keyboard.isKeyPressed(SDL_SCANCODE_DOWN))
           - static_cast<float>(keyboard.isKeyPressed(SDL_SCANCODE_W) || keyboard.isKeyPressed(SDL_SCANCODE_UP));
    const bool pressed = keyboard.isKeyPressed(SDL_SCANCODE_SPACE);
    if (pressed && !jumpHeld) jump();
    jumpHeld = pressed;
}

void Player::handleJoystick(float joyX, float joyY) {
    inputX += joyX;
    inputY += joyY;
}

void Player::jump() {
    if (!waterAtFoot()) animation.jump();
}

void Player::update(const double dt) {
    // Combine keyboard and touch input, keeping diagonals at the same walking speed.
    const float length = std::hypot(inputX, inputY);
    const float divisor = std::max(1.0f, length);
    const float dx = inputX / divisor;
    const float dy = inputY / divisor;
    const float elapsed = static_cast<float>(std::max(0.0, dt));
    const int steps = std::max(1, static_cast<int>(std::ceil(std::hypot(dx, dy) * speed * elapsed / 4.0f)));
    const float stepTime = elapsed / steps;
    float distance = 0.0f;
    for (int step = 0; step < steps; ++step) {
        waterParticles.update(stepTime);
        const float moveSpeed = waterAtFoot() && !animation.isJumping() ? swimSpeed : speed;
        const float beforeX = x, beforeY = y;
        auto tryMove = [&](float nextX, float nextY) {
            SDL_FPoint foot{nextX + footX, nextY + footY};
            if (terrain) foot = TileModel::clampWorldFoot(foot);
            if (terrain && !terrain->canOccupy(foot)) return false;
            x = foot.x - footX;
            y = foot.y - footY;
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
        if (waterAtFoot() && !animation.isJumping() && moved > 0.001f) {
            const int pose = animation.getFrameIndex();
            waterParticles.travel(moved, x + footX, y + footY - 4.0f,
                                  movedX / moved, movedY / moved, pose >= 17 && pose <= 20);
        } else {
            waterParticles.resetEmission();
        }
    }
    moving = distance > 0.001f;
    const bool enteringWater = !swimming && waterAtFoot() && !animation.isJumping();
    swimming = waterAtFoot() && !animation.isJumping();
    if (enteringWater && moving) waterParticles.enterWater(x + footX, y + footY - 4.0f, dx, dy);
    animation.setSwimming(swimming, moving);
    animation.update(dt, dx, dy, distance);
    // A jump over water becomes swimming only when the landing has finished.
    swimming = waterAtFoot() && !animation.isJumping();
    animation.setSwimming(swimming, moving);
    inputX = inputY = 0.0f;
}

void Player::render(SDL_Renderer* renderer, const float zoom, const float offsetX, const float offsetY) const {
    waterParticles.render(renderer, zoom, offsetX, offsetY, false);
    animation.render(renderer, x * zoom + offsetX, y * zoom + offsetY, 2.0f * zoom);
    waterParticles.render(renderer, zoom, offsetX, offsetY, true);
}
