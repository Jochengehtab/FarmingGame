#pragma once

#include "engine/view/figure_animations.h"
#include "game/view/strategy_sprites.h"

namespace VillageLevelsArt {

// Same cell sizes, cropping and rounded corners as Atlas::draw. Keep the
// extension on the original building's pixel grid even at fractional zoom.
inline void building(SDL_Renderer* renderer, SDL_Texture* texture, StrategyCampaign::Kind kind,
                     bool enemy, int level, SDL_FRect box) {
    if (!texture || level<2 || level>3 || kind<StrategyCampaign::Hall || kind>StrategyCampaign::Tower) return;
    const auto& sprite=StrategySprites::design(kind,enemy);
    const int row=2*(level-2)+enemy;
    const SDL_FRect source{64.f*static_cast<float>(kind),56.f*row,2.f*sprite.width,2.f*sprite.height};
    const float x=std::round(box.x), y=std::round(box.y);
    const SDL_FRect target{x,y,std::round(box.x+box.w)-x,std::round(box.y+box.h)-y};
    if (target.w>0 && target.h>0) SDL_RenderTexture(renderer,texture,&source,&target);
}

inline void post(SDL_Renderer* renderer, SDL_Texture* texture, int index, int level, SDL_FPoint foot, float scale) {
    if (!texture || level<2 || level>3 || index<0 || index>=3) return;
    FigureAnimations::drawCell(renderer,texture,3*(level-2)+index,3,32,32,{16,30},foot,scale,
                               SDL_FLIP_NONE,{255,255,255,255},224);
}

inline void badge(SDL_Renderer* renderer, SDL_Texture* texture, int level, SDL_FPoint center, float scale) {
    if (!texture || level<2 || level>3 || scale<0.7f) return;
    const float pixel=std::clamp(std::floor(scale+0.58f),1.f,4.f);
    FigureAnimations::drawCell(renderer,texture,level-2,2,11,9,{5.5f,4.5f},center,pixel,
                               SDL_FLIP_NONE,{255,255,255,255},288);
}

}
