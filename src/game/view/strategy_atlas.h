#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <memory>
#include <optional>
#include "game/model/village_roster.h"
#include "engine/view/sprite_sequence.h"
#include "engine/view/figure_animations.h"

struct Camera;
class TileModel;

namespace StrategySprites {

enum class UnitClip { Idle, Walk, Attack, Spin, Swim, SwimIdle };
enum class HealthTone { Friendly, Hostile, Gold };

struct UnitMotion {
    SDL_FPoint heading{1,0};
    UnitClip clip = UnitClip::Idle;
    float phase = 0;
    int attackVariant = 0;
    unsigned attackSeed = 0;
    std::optional<SDL_FPoint> attackTarget;
    TroopLook look = TroopLook::Standard;
    double idleSeconds = -1; // Use the atlas clock until this unit first returns to idle.
    int level = 1;
    bool missed = false;
};

class Atlas {
public:
    explicit Atlas(SDL_Renderer* renderer, int onlyKind = -1);

    Atlas(const Atlas&) = delete;
    Atlas& operator=(const Atlas&) = delete;

    ~Atlas();

    void update(float elapsed) { idleClock+=elapsed; }

    void drawPost(SDL_Renderer* renderer, int index, int rank, SDL_FPoint foot, float scale,
                  SDL_Color tint={255,255,255,255}) const;
    void drawBuildingShadow(SDL_Renderer* renderer, TileModel& terrain, const Camera& camera,
                            StrategyCampaign::Kind kind, bool enemy, SDL_FPoint ground, int rank=1) const;

    void drawVines(SDL_Renderer* renderer, SDL_FPoint foot, float zoom, float progress) const;

    void drawHealth(SDL_Renderer* renderer, SDL_FPoint bottom, float zoom, int health, int capacity,
                    HealthTone tone) const;

    SDL_FRect spriteBounds(StrategyCampaign::Kind kind, bool enemy, SDL_FPoint foot, float pixelSize,
                           TroopLook look = TroopLook::Standard) const;

    void draw(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot, float pixelSize,
              SDL_Color tint = {255, 255, 255, 255}, UnitMotion motion = {}) const;

private:
    const int onlyKind;
    FigureAnimations::Texture golemArt;
    FigureAnimations::LevelImpact impact;
    // The upgrade menu shows all three wing cycles side by side.
    std::array<FigureAnimations::Texture,3> beeGestures, dragonflyGestures;
    FigureAnimations::Library gestures;
    mutable std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> shots{nullptr,SDL_DestroyTexture};
    SDL_Texture* scout = nullptr;
    SDL_Texture* scoutSide = nullptr;
    SDL_Texture* scoutAttack = nullptr;
    double idleClock = 0;
    SDL_Texture* healthBars = nullptr;
    SDL_Texture* walls = nullptr;
    struct BuildingFrames {
        struct Release { void operator()(SDL_Texture* p) const { SDL_DestroyTexture(p); } };
        std::array<std::unique_ptr<SDL_Texture,Release>,8> frames;
        void load(SDL_Renderer* renderer, const char* path, int columnWidth);
        SDL_Texture* at(double seconds) const;
    };
    BuildingFrames builderHut, buildings, posts;
    FigureAnimations::LevelSheets unitSheets{"assets/roster_camp.png"};
    FigureAnimations::LevelSheets swimSheets{"assets/roster_swim.png"};
    SDL_Texture* marshalCracks = nullptr;
    SDL_Texture* marshalSwimCracks = nullptr;
    SDL_Texture* marshalVines = nullptr;
    std::array<std::array<SDL_Texture*, StrategyCampaign::DarkMarshal + 1>, 2> textures{};

    SDL_Texture* buildingArt(StrategyCampaign::Kind kind, bool enemy, int rank, SDL_FRect& source) const;
    int unitColumn(StrategyCampaign::Kind kind, bool enemy) const;
    void drawShot(SDL_Renderer* renderer, RosterSprites::Pose pose, SDL_FPoint anchor, SDL_FPoint origin,
                  SDL_FPoint contact, float scale, const UnitMotion& motion, bool beam = false) const;
    void drawExtraFighter(SDL_Renderer* renderer, const StrategyCampaign::Entity& entity, SDL_FPoint foot,
                          float scale, SDL_Color tint, const UnitMotion& motion) const;
};

} // namespace StrategySprites
