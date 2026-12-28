#pragma once

#include <string>
#include "game/model/village_supplies.h"

// The menu, save file and simulation share the same levels. Building slots
// follow construction order, never the order in which sprites are drawn.
class VillageUpgrades {
    using C=StrategyCampaign;
    using Defender=SkeletonEncounter::Defender;
    VillageEconomy& stocks;
    SkeletonEncounter& battle;
    std::vector<Defender>& allies;
    float rivalClock=0;
    int trainingLimit=FigureLevels::maximum;

    struct Site {
        C::Kind kind;
        int number; // zero based among home sites of the same kind
        int localLevel=1;
    };
    std::vector<Site> sites{{C::Hall,0},{C::Workshop,0},{C::Mine,0},{C::Tower,0},{C::Depot,0},{C::Infirmary,0}};

public:
    static constexpr int infirmarySlot=C::Depot+1;
    static constexpr int foundingSites=infirmarySlot+1;
    enum Tab { Squad, Village, Trade };
    struct Target {
        Tab tab=Squad;
        int slot=0;
        bool operator==(const Target&) const = default;
    };

    VillageUpgrades(VillageSupplies& supplies, SkeletonEncounter& encounter, std::vector<Defender>& defenders)
        : stocks(supplies.stocks),battle(encounter),allies(defenders) {}

    void addSite(const IsoBases::Placement& building) {
        const auto kind=building.kind;
        if (building.enemy) {
            battle.addBuilding(building.foot,kind,building.buildingHalfWidth(),building.base);
            return;
        }
        if (kind==C::Tower) battle.addFriendlyTower(building.foot);
        if (kind==C::Wall) battle.addWall(building.foot);
        const auto n=std::count_if(sites.begin(),sites.end(),[&](Site site){return site.kind==kind;});
        sites.push_back({kind,static_cast<int>(n)});
    }

    int count(Tab tab) const {
        if (tab==Squad) return 1+static_cast<int>(allies.size());
        if (tab==Village) return static_cast<int>(sites.size());
        return tab==Trade ? 2*static_cast<int>(VillageTrade::contracts.size()) : 0;
    }
    int defenceIndex(int slot) const { return sites.at(slot).number; }
    int wallIndex(int slot) const { return defenceIndex(slot); }
    C::Kind kind(int slot) const { return sites.at(slot).kind; }
    static constexpr int maximum(Target t) {
        return t.tab==Village || (t.tab==Trade && t.slot%2==0) ? BuildingLevels::maximum : FigureLevels::maximum;
    }
    // Derived from the existing chapter. Free play has no story locks.
    void setStoryProgress(bool leader,int alliances) {
        trainingLimit=leader ? 4+std::clamp(alliances,0,2) : 3;
    }
    int available(Target t) const {
        return maximum(t)==FigureLevels::maximum ? trainingLimit : maximum(t);
    }
    const SkeletonEncounter::Fighter* defence(int slot) const;
    std::pair<int,int> health(Target t) const;
    int level(Target t) const;
    static constexpr int sailingSpeed(int level) { return 125+5*(level-1); }
    int price(Target t) const;
    std::string name(Target t) const;
    std::string effect(Target t) const;
    std::string blocked(Target t) const;
    bool buy(Target t);
    void updateRivals(float elapsed);
    void write(std::ostream& out) const;
    bool read(std::istream& in, std::span<const float> lengths, std::span<const IsoBases::Placement> extra,
              std::span<const float> tradeLengths={});

private:
    void apply(Target t, int next);
    void applyRival(std::size_t index, int next);
    void applyBuilding(int base, C::Kind kind, int number, int next);
};
