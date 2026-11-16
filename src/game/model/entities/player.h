#pragma once
#include <SDL3/SDL.h>
#include "engine/input/keyboard.h"
#include "engine/view/character_animation.h"
#include "engine/view/water_particles.h"

class TileModel;

class Player {
public:
    explicit Player(SDL_Renderer* renderer, TileModel* terrain = nullptr);
    bool setPosition(float worldX, float worldY);
    void handleInput(const Keyboard& keyboard);
    void handleJoystick(float joyX, float joyY);
    void jump();
    void update(double dt);
    void render(SDL_Renderer* renderer, float zoom, float offsetX, float offsetY) const;

    float getX() const { return x; }
    float getY() const { return y; }
    bool isMoving() const { return moving; }
    bool isSwimming() const { return swimming; }
    size_t getWaterParticleCount() const { return waterParticles.activeCount(); }
    bool isJumping() const { return animation.isJumping(); }

private:
    static constexpr float footX = 32.0f;
    static constexpr float footY = 58.0f;
    TileModel* terrain;
    bool waterAtFoot() const;
    void findSpawn();
    float x = 100.0f;
    float y = 100.0f;
    static constexpr float speed = 96.0f;
    static constexpr float swimSpeed = 52.0f;
    float inputX = 0.0f;
    float inputY = 0.0f;
    bool jumpHeld = false;
    bool moving = false;
    bool swimming = false;
    WaterParticles waterParticles;
    CharacterAnimation animation;
};
