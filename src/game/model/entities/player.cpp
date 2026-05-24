#include "player.h"

Player::Player(SDL_Renderer* renderer)
    : x(100.0f),
      y(100.0f),
      speed(200.0f),
      idleAnim(renderer, {
          "assets/character0_idle.png",
          "assets/character1_idle.png",
          "assets/character2_idle.png",
          "assets/character3_idle.png"
      }, 0.25)
{}

void Player::handleInput(const Keyboard& keyboard, double dt) {
    if (keyboard.isKeyPressed(SDL_SCANCODE_W)) y -= speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_S)) y += speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_A)) x -= speed * dt;
    if (keyboard.isKeyPressed(SDL_SCANCODE_D)) x += speed * dt;
}

void Player::update(double dt) {
    idleAnim.update(dt);
}

void Player::render(SDL_Renderer* renderer) {
    idleAnim.render(renderer, x, y, 2.0f);
}