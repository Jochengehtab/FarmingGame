#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/model/village_upgrades.h"

namespace {
using C=StrategyCampaign;
using U=VillageUpgrades;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr,"%s\n",message);
        std::exit(1);
    }
}

struct Village {
    IsoBases bases;
    VillageSupplies supplies;
    SkeletonEncounter battle;
    std::vector<SkeletonEncounter::Defender> allies;
    VillageUpgrades levels{supplies,battle,allies};

    Village() {
        for (auto role : VillageRoster::home) {
            bases.allies.push_back({role.kind,{},false});
            allies.push_back({{},5,5});
        }
        battle.addFriendlyTower({});
        battle.addFighter({},C::DarkMarshal);
        battle.addFighter({},C::Guard,TroopLook::Brummfels,2);
        for (auto kind : {C::Hall,C::Workshop,C::Mine,C::Tower}) {
            bases.buildings.push_back({kind,{},false});
            for (int base : {1,2}) battle.addBuilding({},kind,28,base);
        }
        for (int i=0;i<3;++i) supplies.connectTrader(i,44);
        supplies.update(0,bases,battle);
    }

    std::string save() {
        std::ostringstream stream;
        levels.write(stream);
        supplies.economy().writeHome(stream);
        return stream.str();
    }
};
}

void checkVillageUpgrades() {
    Village home;
    auto& levels=home.levels;
    const auto& economy=home.supplies.economy();
    check(!levels.buy({U::Squad,0}) && levels.level({U::Squad,0})==1,"No upgrades on credit");
    home.supplies.update(1000,home.bases,home.battle);
    levels.updateRivals(1000);
    check(home.battle.fighters()[0].level==1 && !levels.buy({U::Squad,-1}) &&
          !levels.buy({U::Village,4}) && !levels.buy({U::Trade,2}),"No free rival levels or locked purchases");
    for (int i=0;i<2;++i) {
        check(home.supplies.upgradeMarket(),"Reach the next trading route");
        home.supplies.update(100,home.bases,home.battle);
    }
    const std::array<IsoBases::Placement,2> buildings{{{C::Tower,{},false},{C::Mine,{},false}}};
    for (const auto& building : buildings) {
        check(home.supplies.construct(building.kind,180),"Construct a second tower and mine");
        levels.addSite(building);
    }
    check(!levels.buy({U::Village,5}),"Wait until the new line is laid");
    home.supplies.update(3,home.bases,home.battle);
    for (auto tab : {U::Squad,U::Village,U::Trade}) {
        for (int i=0;i<levels.count(tab);++i) {
            const U::Target target{tab,i};
            for (int rank : {1,2}) {
                const int before=economy.ore(0), price=levels.price(target);
                check(levels.level(target)==rank && price>0 && levels.buy(target) &&
                      economy.ore(0)==before-price && levels.level(target)==rank+1,
                      "Each home slot upgrades separately and pays exactly once");
            }
            const int balance=economy.ore(0);
            check(!levels.buy(target) && levels.price(target)==0 && economy.ore(0)==balance,
                  "Third level is final and never charged again");
            if (tab==U::Village && i==3)
                check(home.battle.friendlyTowerLevel(1)==1 && economy.deliveryYield(3)==8,
                      "Founding mine and tower upgrades leave later structures independent");
        }
    }
    home.allies[0].health=0;
    check(home.supplies.replace(0,home.bases,home.allies) && home.allies[0].level==3 &&
          home.allies[0].health==9,"A replacement inherits its post's training");
    const int own=economy.ore(0), rival=economy.ore(1);
    for (int i=0;i<10;++i) levels.updateRivals(35);
    for (const auto& foe : home.battle.fighters()) check(foe.level==3,"Both rivals can develop every post");
    check(economy.ore(0)==own && economy.ore(1)<rival && economy.deliveryYield(2)==12,
          "Rivals pay from their treasury and improve their own deliveries");

    const std::string snapshot=home.save();
    const std::array lengths{180.f};
    Village restored;
    const auto original=restored.save();
    for (const auto& invalid : {"7 4"+snapshot.substr(3),snapshot.substr(0,snapshot.size()/2)}) {
        std::istringstream bad(invalid);
        check(!restored.levels.read(bad,lengths,buildings) && restored.save()==original,
              "Invalid or incomplete levels never partially apply");
    }
    std::istringstream in(snapshot);
    check(restored.levels.read(in,lengths,buildings) && restored.save()==snapshot,
          "All levels including added structures and both rival villages round trip");
}
