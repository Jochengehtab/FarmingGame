#pragma once

#include <SDL3/SDL.h>
#include <SDL3_image/SDL_image.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <random>
#include "game/core/consts.h"
#include "engine/view/figure_animations.h"

class ElectricBee {
public:
    explicit ElectricBee(SDL_Renderer* renderer) {
        const auto path = getAssetPath("assets/electric_bee.png");
        atlas = IMG_LoadTexture(renderer, path.c_str());
        if (atlas) {
            SDL_SetTextureScaleMode(atlas, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(atlas, SDL_BLENDMODE_BLEND);
        } else SDL_Log("Failed to load %s: %s", path.c_str(), SDL_GetError());
        special=FigureAnimations::load(renderer,"assets/bee_specials.png");
    }
    ~ElectricBee() { SDL_DestroyTexture(special); SDL_DestroyTexture(atlas); }
    ElectricBee(const ElectricBee&) = delete;
    ElectricBee& operator=(const ElectricBee&) = delete;

    static constexpr float attackRange = 90.0f;

    // Follow the owner's projected ground position, independent of walkability.
    void update(float dt, SDL_FPoint owner) {
        const SDL_FPoint goal{owner.x - 55, owner.y - 46};
        const float gap = std::hypot(goal.x - position.x, goal.y - position.y);
        if (!active || gap > 220) {
            position = goal;
            active = true;
            discharge = 0;
        } else {
            const float blend = 1.0f - std::exp(-dt * 7.5f);
            position = {std::lerp(position.x, goal.x, blend), std::lerp(position.y, goal.y, blend)};
        }
        flightTime = std::fmod(flightTime + dt, 12.0f);
        cooldown = std::max(0.0f, cooldown - dt);
        discharge = std::max(0.0f, discharge - dt);
        sparkTimer -= dt;
        if (sparkTimer <= 0) {
            // Different wing phases and electrical paths can be combined independently.
            arcFrame = (arcFrame + std::uniform_int_distribution<int>(1,7)(rng)) % 8;
            sparkTimer = std::uniform_real_distribution<float>(0.045f,0.085f)(rng);
            if (discharge > 0) randomizeBolts();
        }
        if (discharge <= 0) facingLeft = false;
    }

    void dismiss() { active = false; discharge = 0; cooldown = 0; }
    bool ready() const { return active && cooldown <= 0; }

    std::optional<std::size_t> target() const {
        return active && discharge > 0 ? std::optional{victim} : std::nullopt;
    }
    void trackImpact(SDL_FPoint target) { impact = target; }

    void strike(SDL_FPoint target, std::size_t id) {
        if (!ready()) return;
        impact = target;
        victim = id;
        facingLeft = target.x < position.x;
        attackVariant=1-attackVariant;
        discharge = dischargeDuration;
        cooldown = 1.8f;
        randomizeBolts();
    }

    void render(SDL_Renderer* renderer, float zoom, float ox, float oy) const {
        if (!active || !atlas) return;
        const auto center = hoveringCenter();
        const auto flip = facingLeft ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
        if (special && discharge>0) {
            const auto& clip=FigureTiming::special[10+attackVariant];
            FigureAnimations::drawCell(renderer,special,clip.start+specialFrame(),7,160,128,
                {static_cast<float>(clip.pivotX),static_cast<float>(clip.pivotY)},
                {center.x*zoom+ox,center.y*zoom+oy},zoom,flip);
            return;
        }
        const SDL_FRect destination{std::round((center.x - spriteWidth/2)*zoom + ox),
                                    std::round((center.y - spriteHeight/2)*zoom + oy),
                                    spriteWidth*zoom,spriteHeight*zoom};
        constexpr std::array wingFrames{0,1,2,3,2,1};
        const int wing = wingFrames[static_cast<int>(flightTime*24) % wingFrames.size()];
        const int legPose = static_cast<int>(flightTime*8) % 4;
        const SDL_FRect body{spriteWidth*wing,0,spriteWidth,spriteHeight};
        const SDL_FRect sparks{spriteWidth*arcFrame,spriteHeight,spriteWidth,spriteHeight};
        const SDL_FRect legs{spriteWidth*legPose,2*spriteHeight,spriteWidth,spriteHeight};
        SDL_RenderTextureRotated(renderer, atlas, &legs, &destination, 0, nullptr, flip);
        SDL_RenderTextureRotated(renderer, atlas, &body, &destination, 0, nullptr, flip);
        SDL_RenderTextureRotated(renderer, atlas, &sparks, &destination, 0, nullptr, flip);
    }

    void renderLightning(SDL_Renderer* renderer, float zoom, float ox, float oy) const {
        if (!active || discharge <= 0) return;
        const auto center = hoveringCenter();
        // Both terminals on the backpack can emit independently.
        for (std::size_t i = 0; i < bolts.size(); ++i) {
            const float socket = i % 2 == 0 ? 32.0f : 19.0f;
            SDL_FPoint terminal{socket-spriteWidth/2,3-spriteHeight/2};
            if (special) {
                const int frame=specialFrame();
                const auto pose=attackVariant ? FigureTiming::bee_hive[frame] : FigureTiming::bee_dash[frame];
                const float angle=pose.angle*3.14159265f/180.0f;
                terminal={pose.x+std::cos(angle)*terminal.x-std::sin(angle)*terminal.y,
                          pose.y+std::sin(angle)*terminal.x+std::cos(angle)*terminal.y};
            }
            const SDL_FPoint start{center.x+(facingLeft?-terminal.x-1:terminal.x),center.y+terminal.y};
            const SDL_FPoint end{impact.x + bolts[i].end.x, impact.y + bolts[i].end.y};
            const SDL_FPoint direction{end.x-start.x,end.y-start.y};
            const float length = std::max(1.0f,std::hypot(direction.x,direction.y));
            const SDL_FPoint normal{-direction.y/length,direction.x/length};
            std::array<SDL_FPoint,8> path{};
            path.front() = start;
            path.back() = end;
            for (std::size_t j=1; j+1<path.size(); ++j) {
                const float t=static_cast<float>(j)/(path.size()-1);
                const float offset=bolts[i].bends[j-1];
                path[j]={std::lerp(start.x,end.x,t)+normal.x*offset,
                         std::lerp(start.y,end.y,t)+normal.y*offset};
            }
            const auto fork=path[3+i%3];
            const SDL_FPoint tip{fork.x+direction.x*0.16f+normal.x*bolts[i].branch,
                                 fork.y+direction.y*0.16f+normal.y*bolts[i].branch};
            // Dark blue rim, cyan glow and white-hot single-pixel core.
            for (int pass=0; pass<2; ++pass) {
                SDL_SetRenderDrawColor(renderer,pass ? 237 : 53,pass ? 255 : 153,255,255);
                const float width=pass ? 1.0f : 3.0f;
                for (std::size_t j=1;j<path.size();++j)
                    pixelLine(renderer,path[j-1],path[j],width,zoom,ox,oy);
                pixelLine(renderer,fork,tip,width,zoom,ox,oy);
            }
            SDL_SetRenderDrawColor(renderer,130,225,255,255);
            pixelLine(renderer,{end.x-5,end.y-3},{end.x-2,end.y-1},1,zoom,ox,oy);
            pixelLine(renderer,{end.x+2,end.y+2},{end.x+5,end.y+5},1,zoom,ox,oy);
        }
    }

private:
    static constexpr float spriteWidth = 56, spriteHeight = 48;
    static constexpr float dischargeDuration = 0.68f;

    struct Bolt {
        std::array<float,6> bends{};
        SDL_FPoint end{};
        float branch = 0;
    };
    SDL_Texture* atlas = nullptr;
    SDL_Texture* special = nullptr;
    int attackVariant = 1;
    SDL_FPoint position{}, impact{};
    bool active = false, facingLeft = false;
    float flightTime = 0, sparkTimer = 0, discharge = 0, cooldown = 0;
    int arcFrame = 0;
    std::size_t victim = 0;
    std::mt19937 rng{std::random_device{}()};
    std::array<Bolt,4> bolts{};

    int specialFrame() const {
        const auto& clip=FigureTiming::special[10+attackVariant];
        const float phase=1.0f-discharge/dischargeDuration;
        return FigureAnimations::frameAt(clip,static_cast<int>(phase*clip.duration));
    }

    SDL_FPoint hoveringCenter() const {
        return {position.x,position.y+3.0f*std::sin(flightTime*6.2831853f/1.2f)};
    }

    void randomizeBolts() {
        std::uniform_real_distribution<float> jitter(-12.0f,12.0f);
        for (auto& bolt : bolts) {
            for (auto& bend : bolt.bends) bend=jitter(rng);
            bolt.end={jitter(rng)*0.55f,jitter(rng)*0.75f};
            bolt.branch=jitter(rng)*1.6f;
        }
    }

    // Rasterize the live discharge in world pixels so it stays sharp at any zoom.
    static void pixelLine(SDL_Renderer* renderer, SDL_FPoint a, SDL_FPoint b,
                          float width, float zoom, float ox, float oy) {
        const int steps=std::max(1,static_cast<int>(std::ceil(std::max(std::abs(b.x-a.x),std::abs(b.y-a.y)))));
        for (int i=0;i<=steps;++i) {
            const float t=static_cast<float>(i)/steps;
            const float x=std::round(std::lerp(a.x,b.x,t))-(width-1)/2;
            const float y=std::round(std::lerp(a.y,b.y,t))-(width-1)/2;
            const SDL_FRect pixel{std::round(x*zoom+ox),std::round(y*zoom+oy),
                                  std::max(1.0f,zoom*width),std::max(1.0f,zoom*width)};
            SDL_RenderFillRect(renderer,&pixel);
        }
    }
};
