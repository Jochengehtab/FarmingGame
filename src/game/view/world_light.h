#pragma once
#include <array>
#include <memory>
#include <vector>
#include "game/model/day_cycle.h"

class WorldModel;

class WorldLight {
public:
    WorldLight(SDL_Renderer* renderer,const WorldModel& map);
    void attach(SDL_Renderer* renderer);
    void prepare(Daylight initial);
    void render(const SDL_FRect& dst,const SDL_FRect& screen);
    void village(SDL_FPoint center,float zoom) const;
    Daylight sky;

private:
    SDL_Renderer* renderer;
    const int width,height;
    const bool singleMap;
    struct Sample {
        float elevation,dx,dy,ambient;
        bool water;
    };
    std::vector<Sample> samples;
    std::vector<float> horizon;
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> art{nullptr,SDL_DestroySurface};
    std::vector<SDL_Color> initialLight;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> lightmap{nullptr,SDL_DestroyTexture};
    decltype(lightmap) windows{nullptr,SDL_DestroyTexture};
    std::array<std::array<SDL_Color,3>,3> palette{};
    Daylight cached;
    bool ready=false;
    void refresh();
    void shadePixels(void* buffer,int pitch);
};
