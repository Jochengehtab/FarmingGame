#pragma once
#include <SDL3/SDL.h>
#include "engine/input/keyboard.h"
#include "engine/view/character_animation.h"

class Player {
public:
    explicit Player(SDL_Renderer* renderer);
    void handleInput(const Keyboard& keyboard);
    void handleJoystick(float joyX, float joyY);
    void jump();
    void update(double dt);
    void render(SDL_Renderer* renderer, float zoom, float offsetX, float offsetY) const;

    float getX() const { return x; }
    float getY() const { return y; }
    bool isMoving() const { return moving; }
    bool isJumping() const { return animation.isJumping(); }

private:
    float x = 100.0f;
    float y = 100.0f;
    static constexpr float speed = 96.0f;
    float inputX = 0.0f;
    float inputY = 0.0f;
    bool jumpHeld = false;
    bool moving = false;
    CharacterAnimation animation;
};
