#pragma once

#include "game/model/village_upgrades.h"

// One of a pair hired with a hut. Jobs use stable home-site numbers, never
// pointers into the growing building, wall or tower vectors.
class VillageBuilder {
public:
    enum Motion { Idle, Walking, Hammering };
    enum Result { Busy, Completed, Obstructed, Unsafe };

    VillageBuilder(int hutSlot, SDL_FPoint hut, bool redHelmet);

    bool moveTo(SDL_FPoint goal, TileModel& terrain);
    bool assign(int slot, const VillageUpgrades& village, TileModel& terrain);
    Result update(float dt, const VillageUpgrades& village, SkeletonEncounter& battle,
                  TileModel& terrain, SDL_FPoint hero, std::span<const SkeletonEncounter::Defender> allies);
    void write(std::ostream& out) const;
    bool read(std::istream& in, const VillageUpgrades& village, TileModel& terrain,
              bool legacy=false, bool hasGoal=true);

    SDL_FPoint home, position;
    bool red, left;
    Motion motion=Idle;
    float phase=0;
    int target=-1;

private:
    int hutSlot;
    std::vector<SDL_FPoint> route;
    SDL_FPoint stand(const SkeletonEncounter::Fighter& building) const;
    bool plan(TileModel& terrain, SDL_FPoint goal);
    void start(Motion next);
};
