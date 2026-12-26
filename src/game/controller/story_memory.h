#pragma once
#include "engine/view/character_animation.h"
#include "game/model/fourth_beat.h"
#include "game/view/strategy_atlas.h"

// A non-interactive illustration inside the village dialogue.
class StoryMemory {
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> art;
    CharacterAnimation hero;
    StrategySprites::Atlas marshal,bee,golem;
    FourthBeat::Step last=FourthBeat::Count;
    float clock=0,age=0;
public:
    explicit StoryMemory(SDL_Renderer* renderer);
    void update(double dt,const FourthBeat& tale);
    void draw(SDL_FRect box,const FourthBeat& tale);
};
