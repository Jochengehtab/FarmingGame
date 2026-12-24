#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include "engine/view/roster_timing.h"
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
                     SDL_FlipMode flip, SDL_Color tint = {255,255,255,255}, int top = 0) {
    if (flip == SDL_FLIP_HORIZONTAL) pivot.x=width-pivot.x;
    const SDL_FRect source{static_cast<float>(index%columns*width),static_cast<float>(top+index/columns*height),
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

// Each slot owns one sheet. Load its texture on first use.
class Texture {
public:
    template<std::size_t N>
    bool draw(SDL_Renderer* renderer, const RosterSprites::Sheet<N>& sheet, RosterSprites::Pose pose,
              SDL_FPoint anchor, float scale, SDL_FlipMode flip, SDL_Color tint) const {
        if (!texture) texture.reset(load(renderer,sheet.path));
        if (!texture) return false;
        const auto& clip = sheet.clips.at(pose.index);
        drawCell(renderer,texture.get(),clip.frame(pose.phase),clip.columns,clip.width,clip.height,
                 {static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)},
                 anchor,scale,flip,tint,clip.top);
        return true;
    }

private:
    mutable std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
};

// A head detail follows the same source frame and horizontal reflection as the body.
inline SDL_FPoint headAnchor(const RosterSprites::Clip& clip, float phase, SDL_FPoint foot,
                            float scale, SDL_FlipMode flip) {
    if (clip.headOffsets.empty()) return foot;
    const auto [x,y]=clip.headOffsets[clip.frame(phase)];
    return {foot.x+(flip==SDL_FLIP_HORIZONTAL ? -x : x)*scale,foot.y+y*scale};
}

class Library {
public:
    Library(SDL_Renderer*, bool hero, bool enabled = true) : hero(hero), enabled(enabled) {}

    RosterSprites::Pose idlePose(int role, SpriteSequence::Facing facing, float elapsed) const {
        if (!available(role,facing)) return {-1,0};
        const int offset = facing.row*8;
        auto pose = RosterSprites::idle(std::span(roles[role]->clips).subspan(offset,5),elapsed,1400);
        if (pose.index>=0) pose.index+=offset;
        return pose;
    }

    bool drawIdle(SDL_Renderer* renderer, int role, SpriteSequence::Facing facing, SDL_FPoint foot,
                  float scale, RosterSprites::Pose pose, SDL_Color tint = {255,255,255,255}) const {
        if (pose.index<0 || !available(role,facing)) return false;
        return textures[role].draw(renderer,*roles[role],pose,foot,scale,facing.flip,tint);
    }

    bool drawAttack(SDL_Renderer* renderer, int role, int variant, SpriteSequence::Facing facing,
                    SDL_FPoint foot, float scale, float phase, SDL_Color tint = {255,255,255,255}) const {
        if (!available(role,facing)) return false;
        if ((hero || role==8) && variant>=3) {
            const auto& sheet = hero ? RosterSprites::rose : RosterSprites::eclipse;
            return special.draw(renderer,sheet,{facing.row*2+(variant-3)%2,phase},foot,scale,facing.flip,tint);
        }
        const int clip = facing.row*8 + 5 + std::max(0,variant)%3;
        return textures[role].draw(renderer,*roles[role],{clip,phase},foot,scale,facing.flip,tint);
    }

private:
    static constexpr std::array roles{
        &RosterSprites::hero, &RosterSprites::worker, &RosterSprites::blade, &RosterSprites::shield,
        &RosterSprites::spark, &RosterSprites::guard, &RosterSprites::archer,
        &RosterSprites::enemy_worker, &RosterSprites::marshal
    };
    bool available(int role, SpriteSequence::Facing facing) const {
        return enabled && role>=0 && role<static_cast<int>(roles.size()) && hero==(role==0) && facing.row<5;
    }
    bool hero, enabled;
    std::array<Texture,roles.size()> textures;
    Texture special;
};
} // namespace FigureAnimations
