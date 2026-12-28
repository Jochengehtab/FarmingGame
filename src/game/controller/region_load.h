#pragma once
#include "tile_scene.h"
#include <functional>

// Owned by the world map until the tactical view has drawn a complete frame.
class RegionLoad {
public:
    RegionLoad(SDL_Renderer* renderer,Selection site,size_t index,bool added);
    ~RegionLoad();
    const size_t index;
    const bool added;
    bool singleMap=false;
    bool homecoming=false;
    std::optional<SDL_FPoint> target;
    std::optional<DayCycle> arrival;
    bool showMap() const { return elapsed<fadeIn; }
    void drawCached(const std::function<void()>& paint);
    std::unique_ptr<TileScene> update(SceneManager& scenes,double dt);
    void render(double fps);

private:
    static constexpr float fadeIn=.23f,fadeOut=.30f;
    SDL_Renderer* renderer;
    Selection site;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> art;
    decltype(art) snapshot{nullptr,SDL_DestroyTexture};
    StrategySprites::Atlas::Preparation sheets;
    std::unique_ptr<TileScene> village;
    size_t warmIndex=0;
    enum Stage { Buildings, Village, Layout, Ground, Figures, FirstFrame, Ready } stage=Buildings;
    float elapsed=0,reveal=0,progress=0,goal=0;
};
