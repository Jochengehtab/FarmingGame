#pragma once

#include <optional>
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
    void setVillageLeader(bool elected) { stocks.setVillageLeader(elected); }
    const auto& buildings() const { return sites; }

    bool update(float elapsed, const IsoBases& bases, SkeletonEncounter& battle) {
        sites = {};
        const auto mark = [&](int base, C::Kind kind) {
            auto& site = sites[base];
            if (kind==C::Hall) site.hall=true;
            if (kind==C::Workshop) site.workshop=true;
            if (kind==C::Mine) site.mine=true;
            if (kind==C::Depot) site.depot=true;
            if (kind==C::BuilderHut) site.builderHut=true; // The crew survives a destroyed hut.
        };
        int homeMine=0;
        for (const auto& building : bases.buildings) {
            if (building.enemy) continue;
            const auto kind=building.kind;
            if (kind==C::Hall && battle.hall().isBuilding() && !battle.hall().health) continue;
            if (kind==C::Mine) {
                const int number=homeMine++;
                if (const auto* mine=battle.facility(kind,number)) {
                    stocks.setMineIntact(0,number,mine->health>0);
                    if (!mine->health) continue;
                }
            } else if (kind==C::Workshop || kind==C::Depot) {
                if (const auto* site=battle.facility(kind); site && !site->health) continue;
            }
            mark(0,kind);
        }
        const auto& foes = battle.fighters();
        std::array<int,VillageRoster::villageCount> mines{};
        for (const auto& foe : foes) {
            if (!foe.isBuilding()) continue;
            if (foe.kind==C::Mine) {
                const int number=mines[foe.base]++;
                if (!foe.health) stocks.destroyMine(foe.base,number);
            }
            if (foe.health>0) mark(foe.base,foe.kind);
        }
        const bool unloaded=stocks.update(elapsed,sites);

        // A stored surplus must not bring a guard back in the same frame as the hit.
        fallenTime.resize(foes.size());
        for (std::size_t i=0;i<foes.size();++i) {
            const auto& foe=foes[i];
            if (foe.health>0 || foe.isBuilding() || foe.isLeader()) {
                fallenTime[i]=0;
                continue;
            }
            fallenTime[i]+=elapsed;
            if (fallenTime[i]>=8.0f && stocks.recruit(foe.base,foe.kind)) {
                battle.revive(i);
                fallenTime[i]=0;
            }
        }
        return unloaded;
    }

    void disconnect(std::size_t line) { stocks.disconnect(line); }
    void resetRails() { stocks.resetRails(); }
    void appendRail(RailTraffic::Path path) { stocks.appendRail(std::move(path)); }
    void syncRails() { stocks.update(0,sites); }
    void setCrossings(std::vector<RailCrossing> crossings) { stocks.setCrossings(std::move(crossings)); }

    void connectTrader(int i, double length, double position=-1) { stocks.connectTrader(i,length,position); }
    bool storeWood() { return stocks.storeWood(); }
    bool plant(int x,int y) { return stocks.plant(x,y); }
    bool toggleTrader(int i) { return stocks.toggleTrader(i); }
    bool upgradeMarket() { return stocks.upgradeMarket(); }
    bool canReachMarket(int base) const {
        return base>0 && base<VillageRoster::villageCount && sites[0].hall && sites[base].hall;
    }

    bool negotiate(int base,SkeletonEncounter& battle) {
        if (!canReachMarket(base) || stocks.ore(0)<VillageTrade::treatyCost || !battle.makePeace(base)) return false;
        stocks.payTreaty(base);
        return true;
    }

    bool tradeWith(int slot,int base,const SkeletonEncounter& battle) {
        return canReachMarket(base) && battle.allied(base) && stocks.market.assign(slot,base);
    }

    bool dispatch(int slot,double distance,const SkeletonEncounter& battle) {
        const auto& trip=stocks.trade().shipment(slot);
        return canReachMarket(trip.base) && battle.allied(trip.base) && stocks.market.dispatch(slot,distance);
    }

    bool advanceShipment(int slot,double elapsed,const SkeletonEncounter& battle) {
        const auto& trip=stocks.trade().shipment(slot);
        if (!trip.base) return false;
        if (!trip.returning() && (!canReachMarket(trip.base) || !battle.allied(trip.base))) {
            stocks.market.recall(slot);
            return false;
        }
        return stocks.advanceShipment(slot,elapsed);
    }
    bool readRivals(std::istream& in) { return stocks.readRivals(in); }

    bool construct(C::Kind kind, float railLength, int base=0) {
        return stocks.construct(kind,railLength,base);
    }

    bool recallHero(SkeletonEncounter& battle,Player& player,SDL_FPoint spawn) {
        constexpr auto kind=VillageRoster::recruitKind(0);
        if (!stocks.canRecruit(0,kind) || !battle.recallPlayer(player,spawn)) return false;
        return stocks.recruit(0,kind);
    }

    void beginStory(std::span<Defender> allies) {
        stocks.foundation=true;
        stocks.partsLeft.fill(VillageEconomy::partCount);
        auto& shaft=stocks.routes[0];
        shaft.laying=VillageEconomy::shaftSeconds;
        shaft.seconds=-shaft.laying;
        shaft.active=shaft.open=false;
        for (auto& unit:allies) unit.health=0;
    }

    bool buildShaft() {
        if (!stocks.foundation || !stocks.routes[0].connected || !sites[0].hall || !sites[0].depot) return false;
        stocks.foundation=false;
        return true;
    }

    // Squad slots include the hero at zero. Pay only once the final unit
    // has a free place to stand. Partial builds never join a battle.
    bool fitPart(int slot, std::span<Defender> allies, std::optional<SDL_FPoint> spawn) {
        if (!stocks.canFit(slot) || slot>int(allies.size()) || allies[slot-1].health) return false;
        auto& left=stocks.partsLeft[slot-1];
        if (left==1 && !spawn) return false;
        if (!stocks.payForUpgrade(0,stocks.partCost(slot,stocks.fitted(slot)))) return false;
        if (--left==0) {
            auto& unit=allies[slot-1];
            unit={*spawn,unit.maxHealth,unit.maxHealth,0,unit.level};
        }
        return true;
    }

    bool replace(std::size_t slot, const IsoBases& bases, std::span<Defender> allies) {
        if (slot>=allies.size() || slot>=bases.allies.size() || allies[slot].health>0) return false;
        if (stocks.unfinished(int(slot)+1)) return false;
        const auto& post=bases.allies[slot];
        if (!stocks.recruit(0,post.kind)) return false;
        const int hp=allies[slot].maxHealth;
        allies[slot]={post.foot,hp,hp,0,allies[slot].level};
        return true;
    }

private:
    VillageEconomy stocks;
    std::array<VillageEconomy::Buildings,VillageRoster::villageCount> sites{};
    std::vector<float> fallenTime;
};
