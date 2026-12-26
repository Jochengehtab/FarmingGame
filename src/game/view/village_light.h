#pragma once
#include <memory>
#include <vector>
#include "game/model/day_cycle.h"
#include "game/model/strategy_campaign.h"

class VillageBuilder;

class VillageLight {
public:
    explicit VillageLight(SDL_Renderer* renderer);
    // Row order in the MCP sheet. The last tile contains the contact rings.
    enum Figure { Flower, Worker, Blade, Shield, Spark, Bee, Dragonfly, Marshal,
                  Guard, Archer, Picker, Brummfels, Builder, Trader, Scout };
    static Figure figureFor(StrategyCampaign::Kind kind,bool enemy);
    void figureShadow(SDL_FPoint foot,float zoom,Figure figure,bool left=false,float lift=0) const;

    // Four corners for a vertical silhouette folded onto the ground.
    static void projection(SDL_Vertex* quad,SDL_FRect uv,SDL_FPoint foot,float width,
                           float height,const Daylight& sky,float opacity,float lift=0);
    void cartShadow(SDL_FPoint foot,float zoom,float height,float width) const;
    void lamp(SDL_FPoint foot,float zoom,StrategyCampaign::Kind kind);
    void finish();
    void headlamp(const VillageBuilder& worker,SDL_FPoint foot,SDL_FPoint target,float zoom) const;

    Daylight sky;

private:
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture,figures,torch;
    struct Glow { SDL_FPoint center; float size; bool pool; };
    std::vector<Glow> lights;
};
