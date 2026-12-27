#pragma once

#include <SDL3/SDL.h>
#include <functional>
#include <vector>

class TileModel;

struct WaterRoute {
    enum Result { Ready, NoLaunch, NoShore, Disconnected, TooClose };
    std::vector<SDL_FPoint> channel;
    std::vector<SDL_FPoint> landing;

    Result plan(TileModel& terrain,SDL_FPoint from,SDL_FPoint target,std::size_t seats,
                const std::function<bool(SDL_FPoint)>& safe);
    SDL_FPoint sample(float progress) const;
};
