#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <optional>
#include "game/model/strategy_campaign.h"
#include "engine/view/sprite_sequence.h"
#include "engine/view/figure_animations.h"
#include "game/view/electric_bee.h"

namespace StrategySprites {

enum class UnitClip { Idle, Walk, Attack, Spin, Swim, SwimIdle };

struct UnitMotion {
    SDL_FPoint heading{1,0};
    UnitClip clip = UnitClip::Idle;
    float phase = 0;
    int attackVariant = 0;
    unsigned attackSeed = 0;
    std::optional<SDL_FPoint> attackTarget;
};

class Atlas {
public:
    explicit Atlas(SDL_Renderer* renderer, int onlyKind = -1);

    Atlas(const Atlas&) = delete;
    Atlas& operator=(const Atlas&) = delete;

    ~Atlas();

    void update(float elapsed) { idleClock=std::fmod(idleClock+elapsed,120.0f); }

    void drawVines(SDL_Renderer* renderer, SDL_FPoint foot, float zoom, float progress) const;

    SDL_FRect spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize) const;

    void draw(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot, float pixelSize,
              SDL_Color tint = {255, 255, 255, 255}, UnitMotion motion = {}) const;

private:
    const int onlyKind;
    FigureAnimations::Library gestures;
    ElectricBee beeArt;
    std::array<FigureAnimations::Texture, StrategyCampaign::Brummfels-StrategyCampaign::Bee+1> roster;
    SDL_Texture* dragonfly = nullptr;
    SDL_Texture* scout = nullptr;
    SDL_Texture* scoutSide = nullptr;
    SDL_Texture* scoutAttack = nullptr;
    float idleClock = 0;
    SDL_Texture* buildingTexture = nullptr;
    SDL_Texture* unitTexture = nullptr;
    SDL_Texture* swimTexture = nullptr;
    SDL_Texture* marshalCracks = nullptr;
    SDL_Texture* marshalSwimCracks = nullptr;
    SDL_Texture* marshalVines = nullptr;
    std::array<std::array<SDL_Texture*, StrategyCampaign::DarkMarshal + 1>, 2> textures{};

    int unitColumn(StrategyCampaign::Kind kind, bool enemy) const;
    void drawExtraFighter(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot,
                          float scale, SDL_Color tint, const UnitMotion& motion) const;
};

} // namespace StrategySprites
