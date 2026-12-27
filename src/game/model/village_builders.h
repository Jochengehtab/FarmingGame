#pragma once

#include "game/model/village_upgrades.h"
#include <algorithm>
#include <optional>

// One of a pair hired with a hut. Jobs use stable home-site numbers, never
// pointers into the growing building, wall or tower vectors.
class VillageBuilder {
public:
    enum Motion { Idle, Walking, Hammering, Chopping };
    enum Result { Busy, Completed, Obstructed, Unsafe, Felled };

    VillageBuilder(int hutSlot, SDL_FPoint hut, bool redHelmet);

    void disembark(SDL_FPoint foot) {
        position=foot;
        route.clear();
        target=treeId=-1;
        toolContact=false;
        start(Idle);
    }
    bool moveTo(SDL_FPoint goal, TileModel& terrain);
    bool fell(int tree, TileModel& terrain);
    bool assign(int slot, const VillageUpgrades& village, TileModel& terrain);
    Result update(float dt, const VillageUpgrades& village, SkeletonEncounter& battle,
                  TileModel& terrain, SDL_FPoint hero, std::span<const SkeletonEncounter::Defender> allies);
    int cel() const { return std::clamp(int(8*phase),0,7); }
    std::optional<SDL_FPoint> lampTarget(const VillageUpgrades& village,TileModel& terrain) const;
    void write(std::ostream& out) const;
    bool read(std::istream& in, const VillageUpgrades& village, TileModel& terrain);

    SDL_FPoint home, position;
    bool red, left;
    Motion motion=Idle;
    bool toolContact=false;
    float phase=0;
    int target=-1, treeId=-1;

private:
    int hutSlot;
    std::vector<SDL_FPoint> route;
    SDL_FPoint stand(const SkeletonEncounter::Fighter& building) const;
    bool plan(TileModel& terrain, SDL_FPoint goal);
    void start(Motion next);
};
