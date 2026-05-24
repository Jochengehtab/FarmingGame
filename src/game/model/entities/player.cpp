#include "player.h"
#include "game/core/consts.h"

Player::Player(SDL_Renderer* renderer)
    : x(100.0f),
      y(100.0f),
      speed(200.0f),
      idleAnim(renderer, {
          getAssetPath("assets/character0_idle.png"),
          getAssetPath("assets/character1_idle.png"),
          getAssetPath("assets/character2_idle.png"),
          getAssetPath("assets/character3_idle.png")
      }, 0.25)
{}

void Player::handleInput(const Keyboard& keyboard, const double dt) {
    if (keyboard.isKeyPressed(SDL_SCANCODE_W)) y -= speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_S)) y += speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_A)) x -= speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_D)) x += speed * dt;
}

void Player::update(const double dt) {
    idleAnim.update(dt);
}

void Player::render(SDL_Renderer* renderer, const float zoom, const float offsetX, const float offsetY) const {
    // Transform world coordinates to screen coordinates
    const float screenX = (x * zoom) + offsetX;
    const float screenY = (y * zoom) + offsetY;

    // Multiply the player's base scale (2.0f) by the camera zoom level
    const float finalScale = 2.0f * zoom;

    idleAnim.render(renderer, screenX, screenY, finalScale);
}

void Player::handleJoystick(float joyX, float joyY, double dt) {
    x += joyX * speed * dt;
    y += joyY * speed * dt;
}
