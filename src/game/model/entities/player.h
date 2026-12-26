#pragma once
#include <SDL3/SDL.h>
#include "engine/input/keyboard.h"
#include "engine/view/character_animation.h"
#include "engine/view/water_particles.h"
#include "game/audio/sound_events.h"

class TileModel;

class Player {
public:
    explicit Player(SDL_Renderer* renderer, TileModel* terrain = nullptr);
    bool setPosition(float worldX, float worldY);
    bool setFootPosition(SDL_FPoint foot) { return setPosition(foot.x - footX, foot.y - footY); }
    SDL_FPoint getFootPosition() const { return {x + footX, y + footY}; }
    SDL_FPoint getVisualFootPosition() const {
        const auto visual = getVisualPosition();
        return {visual.x + footX, visual.y + footY};
    }
    bool hasMoveInput() const { return inputX * inputX + inputY * inputY > 0.0001f; }
    void handleInput(const Keyboard& keyboard);
    void handleJoystick(float joyX, float joyY);
    void moveToward(SDL_FPoint goal, double dt);
    void jump();
    SoundMask update(double dt);
    void render(SDL_Renderer* renderer, float zoom, float offsetX, float offsetY, int level=1,
                SpriteSequence::Cell* body=nullptr) const;

    float getX() const { return x; }
    float getY() const { return y; }
    float getElevation() const;
    SDL_FPoint getVisualPosition() const;
    bool isMoving() const { return moving; }
    bool isFacingLeft() const { return animation.isFacingLeft(); }
    void faceWhileIdle(float xDirection) { animation.faceWhileIdle(xDirection); }
    bool isSwimming() const { return swimming; }
    float playAttack(bool spin, SDL_FPoint heading) { return animation.playAttack(spin, heading); }
    float attackDuration() const { return animation.attackDuration(); }
    void renderImpact(SDL_Renderer* renderer, SDL_FPoint foot, SDL_FPoint target, float height, float zoom, int level) const {
        animation.renderImpact(renderer,foot,target,height,zoom,0,level);
    }
    bool isDiving() const { return animation.isDiving(); }
    bool isEnteringWater() const { return animation.isEnteringWater(); }
    bool isLeavingWater() const { return animation.isLeavingWater(); }
    size_t getWaterParticleCount() const { return waterParticles.activeCount(); }
    bool isJumping() const { return animation.isJumping(); }
    float getJumpHeight() const { return animation.getJumpHeight(); }

private:
    static constexpr float footX = 32.0f;
    static constexpr float footY = 58.0f;
    TileModel* terrain;
    bool waterAtFoot() const;
    bool findSurfacePosition(SDL_FPoint& foot, bool water);
    SDL_FPoint getShorePosition() const;
    void findSpawn();
    SDL_FPoint shoreStart{};
    bool shoreVisualActive = false;
    bool entrySplashPending = false;
    SDL_FPoint lastDryFoot{132.0f, 158.0f};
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
