#pragma once

#include <span>
#include <vector>
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/iso_bases.h"
#include "game/model/village_economy.h"

// Each village pays from its own treasury. A purchase always fills an existing post.
class VillageSupplies {
    friend class VillageUpgrades;
public:
    using C = StrategyCampaign;
    using Defender = SkeletonEncounter::Defender;

    const VillageEconomy& economy() const { return stocks; }
    const auto& buildings() const { return sites; }

    void update(float elapsed, const IsoBases& bases, SkeletonEncounter& battle) {
        sites = {};
        const auto mark = [&](int base, C::Kind kind) {
            auto& site = sites[base];
            if (kind==C::Hall) site.hall=true;
            if (kind==C::Workshop) site.workshop=true;
            if (kind==C::Mine) site.mine=true;
            if (kind==C::Depot) site.depot=true;
        };
        for (const auto& building : bases.buildings)
            if (!building.enemy) mark(0,building.kind);
        const auto& foes = battle.fighters();
        std::array<int,3> mines{};
        for (const auto& foe : foes) {
            if (!foe.isBuilding()) continue;
            if (foe.kind==C::Mine) {
                const int number=mines[foe.base]++;
                if (!foe.health) stocks.destroyMine(foe.base,number);
            }
            if (foe.health>0) mark(foe.base,foe.kind);
        }
        stocks.update(elapsed,sites);

        // A stored surplus must not bring a guard back in the same frame as the hit.
        fallenTime.resize(foes.size());
        for (std::size_t i=0;i<foes.size();++i) {
            const auto& foe=foes[i];
            if (foe.health>0 || foe.isBuilding() || foe.kind==C::DarkMarshal || foe.isGolem()) {
                fallenTime[i]=0;
                continue;
            }
            fallenTime[i]+=elapsed;
            if (fallenTime[i]>=8.0f && stocks.recruit(foe.base,foe.kind)) {
                battle.revive(i);
                fallenTime[i]=0;
            }
        }
    }

    void disconnect(std::size_t line) { stocks.disconnect(line); }
    void appendRail(RailTraffic::Path path) { stocks.appendRail(std::move(path)); }
    void realign(std::size_t line, float length) { stocks.realign(line,length); }
    void syncRails() { stocks.update(0,sites); }

    void connectTrader(int i, double length) { stocks.connectTrader(i,length); }
    bool storeWood() { return stocks.storeWood(); }
    bool toggleTrader(int i) { return stocks.toggleTrader(i); }
    bool upgradeMarket() { return stocks.upgradeMarket(); }
    bool readRivals(std::istream& in) { return stocks.readRivals(in); }
    bool readHome(std::istream& in, std::span<const float> lengths) { return stocks.readHome(in,lengths); }

    bool construct(C::Kind kind, float railLength, int base=0) {
        return stocks.construct(kind,railLength,base);
    }

    bool replace(std::size_t slot, const IsoBases& bases, std::span<Defender> allies) {
        if (slot>=allies.size() || slot>=bases.allies.size() || allies[slot].health>0) return false;
        const auto& post=bases.allies[slot];
        if (!stocks.recruit(0,post.kind)) return false;
        const int hp=allies[slot].maxHealth;
        allies[slot]={post.foot,hp,hp,0,allies[slot].level};
        return true;
    }

private:
    VillageEconomy stocks;
    std::array<VillageEconomy::Buildings,3> sites{};
    std::vector<float> fallenTime;
};
