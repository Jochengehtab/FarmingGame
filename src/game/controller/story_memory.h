#pragma once
#include "game/audio/sound_events.h"
#include "engine/view/character_animation.h"
#include "game/model/story_trial.h"
#include "game/view/strategy_atlas.h"
#include "game/view/village_light.h"

// Staged memories use the same actors and attack clips as the village.
class StoryMemory {
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> art,press,shaft,adversary;
    VillageLight light;
    CharacterAnimation hero;
    StrategySprites::Atlas marshal,bee,golem,dragonfly;
    float clock=0,contact=.8f;
public:
    StoryTrial trial;
    float elapsed() const { return clock; }
    explicit StoryMemory(SDL_Renderer* renderer);
    void begin(const FourthBeat& tale);
    bool update(double dt,const FourthBeat& tale,SoundMask& sounds);
    void draw(SDL_FRect box,const FourthBeat& tale);
};
