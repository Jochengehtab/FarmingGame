#pragma once
#include <SDL3/SDL.h>
#include "game/model/tile_model.h"

class TileRenderer {
public:
    TileRenderer(SDL_Renderer* renderer, TileModel& model)
            : renderer(renderer), model(model) {}

    
private:
    SDL_Renderer* renderer;
    TileModel& model;
};
