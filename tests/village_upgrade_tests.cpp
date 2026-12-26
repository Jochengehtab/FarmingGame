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
        for (auto kind : {C::Hall,C::Workshop,C::Mine,C::Tower,C::Depot}) {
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
    {
        Village prior;
        std::stringstream saved;
        saved<<"7 1 1 1 1 1 1 1\n5 2 3 4 5 6\n6 1 1 1 1 1 1\n10 1 1 2 2 3 3 4 4 5 5\n";
        prior.supplies.economy().writeHome(saved);
        const std::array<IsoBases::Placement,1> added{{{C::Tower,{},false}}};
        check(prior.levels.read(saved,{},added,true) && prior.levels.level({U::Village,1})==3 &&
              prior.levels.name({U::Village,4})=="ERZLAGER" && prior.levels.level({U::Village,4})==1 &&
              prior.levels.level({U::Village,5})==6 && prior.battle.friendlyTowerLevel(1)==6,
              "Old saves insert the depot without transferring barracks or additional tower levels");
        for (const auto& foe : prior.battle.fighters())
            if (foe.isBuilding())
                check(foe.level==(foe.kind==C::Depot?1:2+int(foe.kind)),"Rival depots start at one in old saves");
    }
    Village home;
    auto& levels=home.levels;
    const auto& economy=home.supplies.economy();
    check(!levels.buy({U::Squad,0}) && levels.level({U::Squad,0})==1,"No upgrades on credit");
    home.supplies.update(1000,home.bases,home.battle);
    levels.updateRivals(1000);
    check(home.battle.fighters()[0].level==1 && !levels.buy({U::Squad,-1}) &&
          !levels.buy({U::Village,5}) && !levels.buy({U::Trade,2}),"No free rival levels or locked purchases");
    for (int i=0;i<2;++i) {
        check(home.supplies.upgradeMarket(),"Reach the next trading route");
        home.supplies.update(100,home.bases,home.battle);
    }
    check(levels.health({U::Squad,0})==std::pair{5,5} && levels.health({U::Village,0})==std::pair{10,10} &&
          levels.health({U::Village,1})==std::pair{7,7} && levels.health({U::Village,2})==std::pair{6,6} &&
          levels.health({U::Village,3})==std::pair{8,8},"Hero and building capacities match the combat model");
    const std::array<IsoBases::Placement,5> buildings{{
        {C::Tower,{},false},{C::Mine,{},false},{C::Wall,{64,32},false},{C::Wall,{96,48},false},
        {C::BuilderHut,{224,48},false}}};
    for (const auto& building : buildings) {
        check(home.supplies.construct(building.kind,180),"Construct a second tower, mine, independent wall segments and builder hut");
        levels.addSite(building);
    }
    check(economy.constructionPrice(C::Wall)==9 && home.battle.wall(0).health==10 &&
          home.battle.wall(1).health==10,"Trade discount and initial wall strength");
    check(economy.constructionPrice(C::BuilderHut)==40 && levels.health({U::Village,9})==std::pair{8,8} &&
          buildings.back().buildingHalfWidth()==28,"The hut has its own cost, footprint and capacity");
    check(!levels.buy({U::Village,6}),"Wait until the new line is laid");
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
            if (tab==U::Squad || (tab==U::Trade && i%2)) {
                const int balance=economy.ore(0);
                check(!levels.buy(target) && levels.price(target)==0 && economy.ore(0)==balance,
                      "Fighters and merchants stop at level three");
            }
            if (tab==U::Village && i==3)
                check(home.battle.friendlyTowerLevel(1)==1 && economy.deliveryYield(3)==8,
                      "Founding mine and tower upgrades leave later structures independent");
        }
    }
    home.allies[0].health=0;
    check(home.supplies.replace(0,home.bases,home.allies) && home.allies[0].level==3 &&
          home.allies[0].health==9,"A replacement inherits its post's training");
    const int own=economy.ore(0), rival=economy.ore(1);
    for (int i=0;i<12;++i) levels.updateRivals(35);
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

    home.supplies.update(18000,home.bases,home.battle);
    for (auto tab : {U::Village,U::Trade}) {
        for (int i=0;i<levels.count(tab);i+=tab==U::Village?1:2) {
            U::Target target{tab,i};
            for (int rank=3;rank<20;++rank) {
                const int before=economy.ore(0), price=levels.price(target);
                const auto oldEffect=levels.effect(target);
                check(price>0 && levels.buy(target) && levels.level(target)==rank+1 &&
                      economy.ore(0)==before-price && oldEffect!=levels.effect(target),
                      "Every building upgrade costs ore and changes its effect");
            }
            const int balance=economy.ore(0);
            check(!levels.buy(target) && !levels.price(target) && economy.ore(0)==balance,
                  "No building exceeds twenty or charges again");
            if (tab==U::Village && i==7)
                check(home.battle.wall(0).health==86 && home.battle.wall(1).health==18,
                      "Upgrading one wall to level twenty does not affect its neighbour");
            if (tab==U::Village && i==0) {
                levels.updateRivals(35);
                for (const auto& foe : home.battle.fighters())
                    check(foe.level==(foe.kind==C::Hall?4:3),"Advanced rival upgrades follow the same building type");
            }
            if (tab==U::Village && i==3)
                check(home.battle.friendlyTowerLevel(1)==3 && economy.mineLevel(3)==3,
                      "New sites keep their own ranks past the original cap");
        }
    }
    for (int i=0;i<100;++i) levels.updateRivals(35);
    for (const auto& foe : home.battle.fighters())
        check(foe.level==(foe.isBuilding()?20:3),"Only enemy buildings follow advanced village upgrades");
    check(economy.deliveryYield(0)==63 && economy.deliveryYield(3)==63 &&
          economy.recruitPrice(0,C::Guard)==2,"All mines and the barracks keep their maximum bonuses");
    check(levels.level({U::Village,9})==20 && levels.health({U::Village,9})==std::pair{46,46} &&
          levels.effect({U::Village,9})=="290% REPARATURTEMPO","A fully developed hut speeds up its crew");
    const auto finalState=home.save();
    Village resumed;
    for (int row : {1,2,3}) {
        auto invalid=finalState;
        std::size_t start=0;
        for (int j=0;j<row;++j) start=invalid.find('\n',start)+1;
        start=invalid.find(' ',start)+1;
        if (row==2) start=invalid.find(' ',start)+1; // merchant
        invalid.replace(start,invalid.find(' ',start)-start,row==1?"21":"4");
        std::istringstream bad(invalid);
        check(!resumed.levels.read(bad,lengths,buildings) && resumed.save()==original,
              "Invalid structure and rival ranks cannot partially overwrite the current game");
    }
    std::istringstream full(finalState);
    check(resumed.levels.read(full,lengths,buildings) && resumed.save()==finalState,
          "All buildings at level twenty survive a save and reload");
}
