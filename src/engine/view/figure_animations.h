#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <cmath>
#include "engine/view/figure_timing.h"
#include "engine/view/sprite_sequence.h"
#include "game/core/consts.h"

namespace FigureAnimations {
inline SDL_Texture* load(SDL_Renderer* renderer, const char* name) {
    auto* texture = IMG_LoadTexture(renderer, getAssetPath(name).c_str());
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    } else SDL_Log("Could not load %s: %s", name, SDL_GetError());
    return texture;
}

template<class Clip>
int frameAt(const Clip& clip, int ms) {
    return static_cast<int>(std::upper_bound(clip.ends.begin(),clip.ends.begin()+clip.count,
        std::clamp(ms,0,clip.duration-1))-clip.ends.begin());
}

inline void drawCell(SDL_Renderer* renderer, SDL_Texture* texture, int index, int columns,
                     int width, int height, SDL_FPoint pivot, SDL_FPoint anchor, float scale,
                     SDL_FlipMode flip, SDL_Color tint = {255,255,255,255}) {
    if (flip == SDL_FLIP_HORIZONTAL) pivot.x=width-pivot.x;
    const SDL_FRect source{static_cast<float>(index%columns*width),static_cast<float>(index/columns*height),
                           static_cast<float>(width),static_cast<float>(height)};
    const SDL_FRect target{std::round(anchor.x-pivot.x*scale),std::round(anchor.y-pivot.y*scale),
                           width*scale,height*scale};
    SDL_SetTextureColorMod(texture,tint.r,tint.g,tint.b);
    SDL_RenderTextureRotated(renderer,texture,&source,&target,0,nullptr,flip);
}

// Runtime electrical effects are attached to the live target in screen space.
inline void pixelLine(SDL_Renderer* renderer, SDL_FPoint a, SDL_FPoint b, float width, float scale) {
    if (scale<=0) return;
    const int steps=std::max(1,static_cast<int>(std::ceil(std::max(std::abs(b.x-a.x),std::abs(b.y-a.y))/scale)));
    const float size=std::max(1.0f,width*scale);
    for (int i=0;i<=steps;++i) {
        const float t=static_cast<float>(i)/steps;
        const SDL_FRect pixel{std::round(std::lerp(a.x,b.x,t)-(size-scale)/2),
                             std::round(std::lerp(a.y,b.y,t)-(size-scale)/2),size,size};
        SDL_RenderFillRect(renderer,&pixel);
    }
}

class Library {
public:
    Library(SDL_Renderer* renderer, bool hero, bool enabled = true) : hero(hero) {
        if (!enabled) return;
        idle = load(renderer,hero?"assets/hero_gestures.png":"assets/camp_gestures.png");
        attacks = load(renderer,hero?"assets/hero_attacks.png":"assets/camp_attacks.png");
        if (!hero) special = load(renderer,"assets/marshal_specials.png");
    }
    ~Library() {
        if (idle) SDL_DestroyTexture(idle);
        if (attacks) SDL_DestroyTexture(attacks);
        if (special) SDL_DestroyTexture(special);
    }
    Library(const Library&) = delete;
    Library& operator=(const Library&) = delete;

    // Five complete authored idle gestures separated by a short standing pause.
    bool drawIdle(SDL_Renderer* renderer, int role, SpriteSequence::Facing facing, SDL_FPoint foot,
                  float scale, float elapsed, SDL_Color tint = {255,255,255,255}) const {
        if (!idle || facing.row>=5) return false;
        constexpr int pause=1400;
        const int first=role*25+facing.row*5;
        int cycle=0;
        for (int i=0;i<5;++i) cycle+=pause+FigureTiming::idle[first+i].duration;
        int ms=static_cast<int>(std::fmod(std::max(0.0f,elapsed)*1000.0f,static_cast<float>(cycle)));
        for (int i=0;i<5;++i) {
            if (ms<pause) return false;
            ms-=pause;
            const auto& clip=FigureTiming::idle[first+i];
            if (ms<clip.duration) {
                const int start=hero ? 0 : FigureTiming::idle[25].start;
                drawCell(renderer,idle,clip.start-start+frameAt(clip,ms),hero?32:64,64,64,
                         {32,56},foot,scale,facing.flip,tint);
                return true;
            }
            ms-=clip.duration;
        }
        return false;
    }

    bool drawAttack(SDL_Renderer* renderer, int role, int variant, SpriteSequence::Facing facing,
                    SDL_FPoint foot, float scale, float phase, SDL_Color tint = {255,255,255,255}) const {
        if (facing.row>=5) return false;
        phase=std::clamp(phase,0.0f,1.0f);
        if (role==8 && variant>=3 && special) {
            const auto& clip=FigureTiming::special[facing.row*2+(variant-3)%2];
            const int ms=phase<0.5f ? static_cast<int>(phase*2*clip.hit) :
                clip.hit+static_cast<int>((phase-0.5f)*2*(clip.duration-clip.hit));
            drawCell(renderer,special,clip.start+frameAt(clip,ms),20,160,128,
                     {static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)},
                     foot,scale,facing.flip,tint);
            return true;
        }
        if (!attacks) return false;
        const int localRole=hero?role:role-1;
        const int column=((localRole*3+std::max(0,variant)%3)*5+facing.row)*6;
        const int frame=std::min(5,static_cast<int>(phase*6));
        drawCell(renderer,attacks,column+frame,18,64,64,{32,56},foot,scale,facing.flip,tint);
        return true;
    }

private:
    bool hero;
    SDL_Texture* idle=nullptr;
    SDL_Texture* attacks=nullptr;
    SDL_Texture* special=nullptr;
};
} // namespace FigureAnimations
