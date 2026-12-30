#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include "engine/view/roster_timing.h"
#include "engine/view/shield_idle.h"
#include "engine/view/figure_timing.h"
#include "engine/view/sprite_sequence.h"
#include "game/core/consts.h"
#include "game/model/figure_levels.h"

namespace FigureAnimations {
inline SDL_Texture* load(SDL_Renderer* renderer, const char* name) {
    auto* texture = IMG_LoadTexture(renderer, getAssetPath(name).c_str());
    if (texture) {
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    } else SDL_Log("Could not load %s: %s", name, SDL_GetError());
    return texture;
}

inline SDL_Texture* loadLevel(SDL_Renderer* renderer, const char* path, int level) {
    std::string file=path;
    file.insert(file.size()-4,"_"+std::to_string(level));
    return load(renderer,file.c_str());
}

// Fixed grids can show different levels simultaneously in the same scene.
template<int Count>
class RankedSheets {
    struct Release { void operator()(SDL_Texture* p) const { SDL_DestroyTexture(p); } };
    const char* path;
    mutable std::array<std::unique_ptr<SDL_Texture,Release>,Count> sheets;
public:
    explicit RankedSheets(const char* name) : path(name) {}
    SDL_Texture* get(SDL_Renderer* renderer,int level=1) const {
        const int index=level>=1 && level<=Count ? level-1 : 0;
        auto& current=sheets[index];
        if (!current) current.reset(loadLevel(renderer,path,index+1));
        return current ? current.get() : index ? get(renderer) : nullptr;
    }
};

using LevelSheets=RankedSheets<FigureLevels::maximum>;

template<class Clip>
int frameAt(const Clip& clip, int ms) {
    return static_cast<int>(std::upper_bound(clip.ends.begin(),clip.ends.begin()+clip.count,
        std::clamp(ms,0,clip.duration-1))-clip.ends.begin());
}

inline void drawCell(SDL_Renderer* renderer, SDL_Texture* texture, int index, int columns,
                     int width, int height, SDL_FPoint pivot, SDL_FPoint anchor, float scale,
                     SDL_FlipMode flip, SDL_Color tint = {255,255,255,255}, int top = 0,
                     SpriteSequence::Cell* body = nullptr) {
    if (flip == SDL_FLIP_HORIZONTAL) pivot.x=width-pivot.x;
    const SDL_FRect source{static_cast<float>(index%columns*width),static_cast<float>(top+index/columns*height),
                           static_cast<float>(width),static_cast<float>(height)};
    const SDL_FRect target{std::round(anchor.x-pivot.x*scale),std::round(anchor.y-pivot.y*scale),
                           width*scale,height*scale};
    if (body) { *body={texture,source,target,flip}; return; }
    SDL_SetTextureColorMod(texture,tint.r,tint.g,tint.b);
    SpriteSequence::ReflectionPass::reflect(renderer,texture,source,target,flip);
    SDL_RenderTextureRotated(renderer,texture,&source,&target,0,nullptr,flip);
}

// The sheet stores frost and crown first. Play the repair effects before
// those two equipment upgrades, preserving the original flower variants.
class LevelImpact {
    mutable std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
public:
    bool draw(SDL_Renderer* renderer, SDL_FPoint point, float scale, int level, float progress, bool flower) const {
        if (level<2 || !FigureLevels::valid(level) || progress<0 || progress>1) return false;
        if (!texture) texture.reset(load(renderer,"assets/roster_hits.png"));
        if (!texture) return false;
        // Level 2 through 6: wire, gear, core, frost, crown.
        constexpr int rows[2][FigureLevels::maximum-1]={{4,5,6,0,1},{7,8,9,2,3}};
        const int row=rows[flower][level-2];
        const int frame=std::min(5,static_cast<int>(progress*6));
        drawCell(renderer,texture.get(),row*6+frame,6,32,32,{16,16},point,scale,SDL_FLIP_NONE);
        return true;
    }
};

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

// Each animated role owns one sheet. Retire its old equipment on upgrade.
class Texture {
public:
    void prepare(SDL_Renderer* renderer, const char* path, int level) const {
        if (!FigureLevels::valid(level)) level=1;
        if (!texture || current!=level) {
            texture.reset(loadLevel(renderer,path,level));
            current=level;
            if (!texture && level!=1) {
                texture.reset(loadLevel(renderer,path,1));
                current=1;
            }
        }
    }

    template<std::size_t N>
    bool draw(SDL_Renderer* renderer, const RosterSprites::Sheet<N>& sheet, RosterSprites::Pose pose,
              SDL_FPoint anchor, float scale, SDL_FlipMode flip, SDL_Color tint, int level=1,
              SpriteSequence::Cell* body=nullptr) const {
        prepare(renderer,sheet.path,level);
        if (!texture) return false;
        const auto& clip = sheet.clips.at(pose.index);
        drawCell(renderer,texture.get(),clip.frame(pose.phase),clip.columns,clip.width,clip.height,
                 {static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)},
                 anchor,scale,flip,tint,clip.top,body);
        return true;
    }

private:
    mutable int current=0;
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

    RosterSprites::Pose idlePose(int role, SpriteSequence::Facing facing, double elapsed) const {
        if (!available(role,facing)) return {-1,0};
        const int offset = facing.row*8;
        auto pose = RosterSprites::idle(std::span(roles[role].clips).subspan(offset,5),elapsed);
        if (pose.index>=0) pose.index+=offset;
        return pose;
    }

    bool drawIdle(SDL_Renderer* renderer, int role, SpriteSequence::Facing facing, SDL_FPoint foot,
                  float scale, RosterSprites::Pose pose, SDL_Color tint = {255,255,255,255}, int level=1,
                  SpriteSequence::Cell* body=nullptr) const {
        if (!available(role,facing)) return false;
        if (pose.index<0) {
            // The village warm-up sees the hero's standing pose. Decode the
            // first gesture here, before the three-second rest ends in play.
            if (hero) textures[role].prepare(renderer,roles[role].path,level);
            return false;
        }
        if (role==3 && pose.index==0) {
            static constexpr auto front=RosterSprites::shieldIdleSheet(roles[3]);
            static_assert(front.clips[0].ends.back()==roles[3].clips[0].ends.back());
            return textures[role].draw(renderer,front,pose,foot,scale,facing.flip,tint,level,body);
        }
        return textures[role].draw(renderer,roles[role],pose,foot,scale,facing.flip,tint,level,body);
    }

    bool drawAttack(SDL_Renderer* renderer, int role, int variant, SpriteSequence::Facing facing,
                    SDL_FPoint foot, float scale, float phase, SDL_Color tint = {255,255,255,255}, int level=1,
                    SpriteSequence::Cell* body=nullptr) const {
        if (!available(role,facing)) return false;
        if ((hero || role==8) && variant>=3) {
            const auto& sheet = hero ? rose : eclipse;
            return special.draw(renderer,sheet,{facing.row*2+(variant-3)%2,phase},foot,scale,facing.flip,tint,level,body);
        }
        const int clip = facing.row*8 + 5 + std::max(0,variant)%3;
        return textures[role].draw(renderer,roles[role],{clip,phase},foot,scale,facing.flip,tint,level,body);
    }

private:
    static constexpr auto rose=RosterSprites::levelSheet(RosterSprites::rose,1400);
    static constexpr auto eclipse=RosterSprites::levelSheet(RosterSprites::eclipse,1653);
    static constexpr std::array roles{
        RosterSprites::levelSheet(RosterSprites::hero,1400),
        RosterSprites::levelSheet(RosterSprites::worker), RosterSprites::levelSheet(RosterSprites::blade),
        RosterSprites::levelSheet(RosterSprites::shield), RosterSprites::levelSheet(RosterSprites::spark),
        RosterSprites::levelSheet(RosterSprites::guard), RosterSprites::levelSheet(RosterSprites::archer),
        RosterSprites::levelSheet(RosterSprites::enemy_worker), RosterSprites::levelSheet(RosterSprites::marshal,1653)
    };
    bool available(int role, SpriteSequence::Facing facing) const {
        return enabled && role>=0 && role<static_cast<int>(roles.size()) && hero==(role==0) && facing.row<5;
    }
    bool hero, enabled;
    std::array<Texture,roles.size()> textures;
    Texture special;
};
} // namespace FigureAnimations
