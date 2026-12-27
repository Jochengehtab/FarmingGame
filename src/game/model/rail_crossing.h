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
    struct Barrier {
        static constexpr float preflash=.24f, lowering=.70f, lifting=.60f;
        float elapsed=0, position=0, clearTime=0;
        bool opening=false, served=false;

        bool warning() const { return elapsed>0; }
        bool closed() const { return position==1 && !opening; }
        void update(float dt, bool approaching, bool occupied, bool queued);
    } barrier;

    static void survey(std::vector<RailCrossing>& result, int road, const TradeRoad& route,
                       std::size_t line, std::span<const Sample> path, int stop);
};
