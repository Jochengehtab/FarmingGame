#pragma once

#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include "engine/view/figure_animations.h"

class ElectricBee {
public:
    explicit ElectricBee(SDL_Renderer* renderer, bool enabled = true) {
        if (!enabled) return;
        atlas=FigureAnimations::load(renderer,"assets/electric_bee.png");
        special=FigureAnimations::load(renderer,"assets/bee_specials.png");
    }
    ~ElectricBee() {
        if (special) SDL_DestroyTexture(special);
        if (atlas) SDL_DestroyTexture(atlas);
    }
    ElectricBee(const ElectricBee&) = delete;
    ElectricBee& operator=(const ElectricBee&) = delete;

    void draw(SDL_Renderer* renderer, SDL_FPoint foot, float scale, bool facingLeft, float elapsed,
              float progress, int variant, std::optional<SDL_FPoint> target, std::uint32_t seed,
              SDL_Color tint = {255,255,255,255}) const {
        if (!atlas) return;
        const SDL_FPoint center{foot.x,foot.y+(-30+2*std::sin(elapsed*6.2831853f/1.2f))*scale};
        const auto flip=facingLeft?SDL_FLIP_HORIZONTAL:SDL_FLIP_NONE;
        const bool attacking=progress>=0.0f;
        const int animation=std::max(0,variant)%2;
        int attackFrame=-1;
        if (special && attacking) {
            const auto& clip=FigureTiming::special[10+animation];
            attackFrame=FigureAnimations::frameAt(clip,static_cast<int>(progress*clip.duration));
            FigureAnimations::drawCell(renderer,special,clip.start+attackFrame,7,160,128,
                {static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)},center,scale,flip,tint);
        } else {
            constexpr std::array wingFrames{0,1,2,3,2,1};
            const int wing=wingFrames[static_cast<int>(elapsed*24)%wingFrames.size()];
            const int leg=static_cast<int>(elapsed*8)%4;
            std::mt19937 sparks(seed+static_cast<std::uint32_t>(elapsed*19)*0x9e3779b9u);
            const int arc=static_cast<int>(sparks()%8);
            for (const int index : {16+leg,wing,8+arc})
                FigureAnimations::drawCell(renderer,atlas,index,8,56,48,{28,24},center,scale,flip,tint);
        }
        if (attacking && target) {
            const auto pulse=static_cast<std::uint32_t>(progress*26);
            std::mt19937 rng(seed^((pulse+1)*0x85ebca6bu));
            std::uniform_real_distribution<float> jitter(-12.0f,12.0f);
            for (int i=0;i<4;++i) {
                SDL_FPoint terminal{i%2==0?4.0f:-9.0f,-21.0f};
                if (attackFrame>=0) {
                    const auto pose=animation ? FigureTiming::bee_hive[attackFrame] : FigureTiming::bee_dash[attackFrame];
                    const float angle=pose.angle*3.14159265f/180.0f;
                    terminal={pose.x+std::cos(angle)*terminal.x-std::sin(angle)*terminal.y,
                              pose.y+std::sin(angle)*terminal.x+std::cos(angle)*terminal.y};
                }
                const SDL_FPoint start{center.x+(facingLeft?-terminal.x-1:terminal.x)*scale,
                                       center.y+terminal.y*scale};
                const SDL_FPoint end{target->x+jitter(rng)*0.55f*scale,target->y+jitter(rng)*0.75f*scale};
                const SDL_FPoint direction{end.x-start.x,end.y-start.y};
                const float length=std::max(1.0f,std::hypot(direction.x,direction.y));
                const SDL_FPoint normal{-direction.y/length,direction.x/length};
                std::array<SDL_FPoint,8> path{};
                path.front()=start;
                path.back()=end;
                for (std::size_t j=1;j+1<path.size();++j) {
                    const float t=static_cast<float>(j)/(path.size()-1);
                    const float offset=jitter(rng)*scale;
                    path[j]={std::lerp(start.x,end.x,t)+normal.x*offset,
                             std::lerp(start.y,end.y,t)+normal.y*offset};
                }
                const auto fork=path[3+i%3];
                const float branch=jitter(rng)*1.6f*scale;
                const SDL_FPoint tip{fork.x+direction.x*0.16f+normal.x*branch,
                                     fork.y+direction.y*0.16f+normal.y*branch};
                for (int pass=0;pass<2;++pass) {
                    SDL_SetRenderDrawColor(renderer,pass?237:53,pass?255:153,255,255);
                    const float width=pass?1.0f:3.0f;
                    for (std::size_t j=1;j<path.size();++j)
                        FigureAnimations::pixelLine(renderer,path[j-1],path[j],width,scale);
                    FigureAnimations::pixelLine(renderer,fork,tip,width,scale);
                }
            }
        }
    }

private:
    SDL_Texture* atlas = nullptr;
    SDL_Texture* special = nullptr;
};
