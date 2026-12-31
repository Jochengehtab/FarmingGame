#pragma once

#include <memory>
#include "engine/ui/button_skin.h"
#include "game/model/village_roster.h"

struct WaterRoute;

class ShipMenu {
public:
    static constexpr int models=5;
    struct Layout {
        float s,x,y;
        bool compact;
        Layout(int w,int h);
        SDL_FRect bounds() const;
        SDL_FRect previous() const;
        SDL_FRect next() const;
        SDL_FRect card(int index) const;
        SDL_FRect back() const;
        SDL_FRect plan() const;
    };

    struct Hull { int village=0,model=0; };
    int village=0,model=0;
    void render(SDL_Renderer* renderer,int width,int height,const ButtonSkin::Pointer& pointer,double seconds,bool pier=false);
    void sail(SDL_Renderer* renderer,SDL_FPoint anchor,float scale,bool left,double seconds,Hull hull);
    void crossing(SDL_Renderer* renderer,SDL_FPoint anchor,float zoom,double seconds,Hull hull,
                  const WaterRoute& route,float progress,bool returning);
    void sail(SDL_Renderer* renderer,SDL_FPoint anchor,float scale,bool left,double seconds) {
        sail(renderer,anchor,scale,left,seconds,{village,model});
    }
private:
    struct Release { void operator()(SDL_Texture* p) const { SDL_DestroyTexture(p); } };
    std::array<std::unique_ptr<SDL_Texture,Release>,VillageRoster::villageCount> textures;
    std::unique_ptr<SDL_Texture,Release> wake;
    SDL_Texture* atlas(SDL_Renderer* renderer,int faction);
};
