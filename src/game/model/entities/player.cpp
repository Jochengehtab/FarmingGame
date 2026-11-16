#include "player.h"
#include <algorithm>
#include <cmath>

Player::Player(SDL_Renderer* renderer) : animation(renderer) {}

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
    animation.jump();
}

void Player::update(const double dt) {
    // Combine keyboard and touch input, keeping diagonals at the same walking speed.
    const float length = std::hypot(inputX, inputY);
    const float divisor = std::max(1.0f, length);
    const float dx = inputX / divisor;
    const float dy = inputY / divisor;
    moving = length > 0.01f;
    const float elapsed = static_cast<float>(std::max(0.0, dt));
    x += dx * speed * elapsed;
    y += dy * speed * elapsed;
    animation.update(dt, dx, dy, std::hypot(dx, dy) * speed * elapsed);
    inputX = inputY = 0.0f;
}

void Player::render(SDL_Renderer* renderer, const float zoom, const float offsetX, const float offsetY) const {
    animation.render(renderer, x * zoom + offsetX, y * zoom + offsetY, 2.0f * zoom);
}
