#pragma once

#include <SDL3/SDL.h>
#include <span>
#include <vector>

struct TradeRoad;

// Route geometry is rebuilt from the village layout. A crossing can serve
// multiple carts where their lines have already merged at a turnout.
struct RailCrossing {
    struct Sample {
        SDL_FPoint point; // projected rail centre
        float depth;      // unprojected ground y
    };
    struct Passage {
        std::size_t line;
        float laid, position, length;
    };

    int road;
    float distance;
    SDL_FPoint point, direction;
    float depth;
    std::vector<Passage> passages;
    float entry=0, exit=0;
    float gate=0;
    bool warning=false;

    static void survey(std::vector<RailCrossing>& result, int road, const TradeRoad& route,
                       std::size_t line, std::span<const Sample> path, int stop);
};
