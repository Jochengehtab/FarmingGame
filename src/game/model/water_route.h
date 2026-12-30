#pragma once

#include <SDL3/SDL.h>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

class TileModel;

// Spread shoreline exploration across updates on world-sized maps.
class HarbourSearch {
public:
    bool survey(TileModel& terrain,SDL_FPoint post,SDL_FPoint goal,const std::function<bool(SDL_FPoint)>& build);
    bool exhausted() const { return done; }
private:
    struct Frontier;
    std::shared_ptr<Frontier> frontier;
    bool done=false;
};

struct WaterRoute {
    struct Berth {
        SDL_FPoint shore,water;
        std::vector<SDL_FPoint> walkway;
    };
    static std::optional<Berth> berth(TileModel& terrain,SDL_FPoint hut);
    static bool canBoard(TileModel& terrain,SDL_FPoint shore,SDL_FPoint unit);

    enum Result { Ready, NoLaunch, NoShore, Disconnected, TooClose };
    std::vector<SDL_FPoint> channel;
    std::vector<SDL_FPoint> landing;

    Result plan(TileModel& terrain,SDL_FPoint from,SDL_FPoint target,std::size_t seats,
                const std::function<bool(SDL_FPoint)>& safe);
    SDL_FPoint sample(float progress) const;
    bool land(TileModel& terrain,std::size_t seats);
};

// Foot routes never enter water. The squad planner can additionally start
// one water leg from the village's actual launch, then finish on foot.
class TroopRoute {
public:
    SDL_FPoint next(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget);
    bool blocked() const { return stranded; }
    bool planRaid(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget,
                  const WaterRoute::Berth& pier,WaterRoute& trip);
private:
    struct Search;
    std::shared_ptr<Search> search;
    std::vector<SDL_FPoint> stops;
    SDL_FPoint destination{};
    bool stranded=false;
    bool find(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget,const WaterRoute::Berth* pier);
};
