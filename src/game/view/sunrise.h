#pragma once

#include "game/model/game_settings.h"
#include "game/model/day_cycle.h"
#include "game/model/strategy_campaign.h"
#include <memory>
#include <vector>

class TileModel;

// The renderer samples this region once and never advances the simulation.
struct VillageFilm {
    struct Site { SDL_FPoint foot; StrategyCampaign::Kind kind; int level; bool enemy; };
    TileModel& terrain;
    SDL_FPoint hall;
    Daylight light;
    int ending,heroLevel,opponentLevel;
    bool grove=false;
    std::vector<Site> sites;
};
class Sunrise {
public:
    explicit Sunrise(SDL_Renderer* renderer, unsigned seed=0);
    // A panorama prepared without a renderer can be bound on the video thread.
    void attach(SDL_Renderer* renderer);
    Sunrise(SDL_Renderer* renderer,const VillageFilm& village);
    ~Sunrise();
    // The title clock follows local system time unless a minute of the day is supplied.
    void render(SDL_Renderer* renderer,int width,int height,double time,GameSettings::Quality quality,int minuteOfDay=-1);
private:
    Sunrise(SDL_Renderer* renderer,unsigned seed,const VillageFilm* village);
    struct Film;
    std::unique_ptr<Film> film;
    struct Animation;
    std::unique_ptr<Animation> animation;
    struct Ripple { int x,y; float glint; };
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> texture{nullptr,SDL_DestroyTexture};
    std::vector<Uint32> pixels,reflection;
    std::vector<Ripple> river;
    int lastFrame=-1;
};
