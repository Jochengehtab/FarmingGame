#pragma once
#include <memory>
#include <vector>
#include "engine/view/roster_sheet.h"
#include "engine/view/sprite_sequence.h"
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
    void cast(SDL_FPoint foot,float zoom,Figure figure,const SpriteSequence::Cell& body,float lift=0) const;
    void figureShadow(SDL_FPoint foot,float zoom,Figure figure,bool left=false,float lift=0,
                      RosterSprites::Pose pose={0,0},int level=1,const SpriteSequence::Cell* body=nullptr) const;

    // Four corners for a vertical silhouette folded onto the ground.
    static void projection(SDL_Vertex* quad,SDL_FRect uv,SDL_FPoint foot,float width,
                           float height,const Daylight& sky,float opacity,float lift=0);
    void cartShadow(SDL_FPoint foot,float zoom,float height,float width) const;
    void lamp(SDL_FPoint foot,float zoom,StrategyCampaign::Kind kind,int level=1);
    static void grade(SDL_Renderer* renderer,const Daylight& sky);
    void finish();
    void headlamp(const VillageBuilder& worker,SDL_FPoint foot,SDL_FPoint target,float zoom) const;

    Daylight sky;

private:
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture,figures,torch;
    mutable std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> beeShadows{nullptr,SDL_DestroyTexture};
    struct Glow { SDL_FPoint center; float size; bool pool; };
    std::vector<Glow> lights;
};
