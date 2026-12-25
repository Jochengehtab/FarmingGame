#pragma once

#include "game/view/village_panel.h"
#include "game/view/mine_rail.h"

struct UpgradeMenu {
    using U=VillageUpgrades;
    static constexpr int pageSize=8;
    float x,y,s;
    int rows,pages;

    UpgradeMenu(int width, int height, int count) {
        const auto hud=VillagePanel::layout(width,height);
        rows=std::min(pageSize/2,(count+1)/2);
        pages=(count+pageSize-1)/pageSize;
        x=10;
        y=hud.option(0).y;
        // Leave the bottom right corner free for GO BACK on narrow displays.
        const float bottom=width<490 ? 62.f : 10.f;
        s=std::max(0.1f,std::min({hud.scale,(width-20)/350.f,(height-y-bottom)/totalHeight()}));
    }

    float totalHeight() const { return 36+rows*45+(pages>1?33:0)+149.f; }
    SDL_FRect rect(float left,float top,float w,float h) const { return {x+left*s,y+top*s,w*s,h*s}; }
    SDL_FRect bounds() const { return rect(0,0,350,totalHeight()); }
    SDL_FRect tab(int i) const { return rect(2+i*116.f,2,114,30); }
    SDL_FRect item(int i) const { return rect(3+(i%2)*173.f,36+(i/2)*45.f,171,43); }
    SDL_FRect arrow(int i) const { return rect(3+i*279.f,36+rows*45.f,65,30); }
    SDL_FRect buy() const { return rect(4,totalHeight()-38,342,34); }

    void draw(SDL_Renderer* renderer, const U& levels, U::Target focus, int ore,
              const StrategySprites::Atlas& atlas, const FigureAnimations::LevelSheets& friends,
              const FigureAnimations::LevelSheets& traders, const MineRail::CartSheets& carts) const;
};
