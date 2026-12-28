#pragma once

#include <memory>
#include "engine/ui/button_skin.h"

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

    int village=0,model=0;
    void render(SDL_Renderer* renderer,int width,int height,const ButtonSkin::Pointer& pointer,double seconds,bool pier=false);
    void sail(SDL_Renderer* renderer,SDL_FPoint anchor,float scale,bool left,double seconds);
private:
    int loaded=-1;
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    SDL_Texture* atlas(SDL_Renderer* renderer);
};
