#pragma once
#include <memory>
#include <vector>
#include "game/model/day_cycle.h"
#include "game/model/strategy_campaign.h"

class VillageLight {
public:
    explicit VillageLight(SDL_Renderer* renderer);
    enum Shape { Person, Wings, Cart };

    // Four corners for a vertical silhouette folded onto the ground.
    static void projection(SDL_Vertex (&quad)[4],SDL_FRect uv,SDL_FPoint foot,float width,
                           float height,const Daylight& sky,float opacity,float lift=0);
    void shadow(SDL_FPoint foot,float zoom,Shape shape,float height,float width,float lift=0) const;
    void lamp(SDL_FPoint foot,float zoom,StrategyCampaign::Kind kind);
    void finish();

    Daylight sky;

private:
    SDL_Renderer* renderer;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture;
    struct Glow { SDL_FPoint center; float size; bool pool; };
    std::vector<Glow> lights;
};
