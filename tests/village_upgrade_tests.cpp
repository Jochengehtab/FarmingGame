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

// Two short branches, then reinvest ore in the cheapest available upgrade.
// Use actual delivery and trade clocks without combat expenses.
void checkVillagePacing() {
    Village town;
    auto& levels=town.levels;
    const auto& stocks=town.supplies.economy();
    for (int i=0;i<3;++i) town.supplies.connectTrader(i,300);
    for (int second=5;second<=3*3600;second+=5) {
        town.supplies.update(5,town.bases,town.battle);
        if (levels.count(U::Village)<U::foundingSites+2) {
            if (town.supplies.construct(C::Mine,192)) levels.addSite({C::Mine,{},false});
            continue;
        }
        town.supplies.upgradeMarket();
        U::Target next;
        int cheapest=0;
        for (auto tab : {U::Village,U::Squad,U::Trade}) {
            for (int i=0;i<levels.count(tab);++i) {
                const U::Target target{tab,i};
                const int cost=levels.price(target);
                if (cost && (!cheapest || cost<cheapest) && levels.blocked(target).empty()) {
                    cheapest=cost;
                    next=target;
                }
            }
        }
        if (!cheapest && stocks.trade().complete()) {
            check(second>=3600,"Full development should still take at least an hour with three mines");
            return;
        }
        if (cheapest && stocks.ore(0)>=cheapest) check(levels.buy(next),"Buy the quoted upgrade");
        if (second==1200)
            check(stocks.trade().complete() && stocks.hallLevel(0)>=4 && stocks.hallLevel(0)<15,
                  "After twenty minutes trade is active and the hall is still progressing");
    }
    check(false,"The three-mine village should finish within three hours");
}
}

void checkStoryFoundry() {
    Village town;
    auto& supplies=town.supplies;
    const auto& economy=supplies.economy();
    const SDL_FPoint post{16,8};
    supplies.beginStory(town.allies);
    supplies.update(100,town.bases,town.battle);
    check(economy.firstCompanionPending() && economy.needsShaft() && economy.ore(0)==0 &&
          !economy.running(0) && !economy.trackProgress(0) && economy.ore(1)>0,
          "The story foundation produces nothing while other villages keep their mines");
    check(supplies.buildShaft() && !supplies.buildShaft(),"Build the free founding shaft only once");
    supplies.update(3,town.bases,town.battle);
    check(economy.trackProgress(0)==.5f && economy.orePerSecond(0)==0,"Build before earning");
    const std::array<float,3> routes{44,44,44};
    Village loaded;
    std::istringstream saved(town.save());
    check(loaded.levels.read(saved,{},{},routes) && loaded.save()==town.save(),"Keep a half-laid rail");
    supplies.update(3.1f,town.bases,town.battle);
    check(economy.running(0) && !economy.ore(0) && !supplies.fitPart(2,town.allies,post),
          "No advance on the first cartload");
    supplies.update(7.2f,town.bases,town.battle);
    check(economy.ore(0)==18 && supplies.fitPart(2,town.allies,{}) && !economy.ore(0) &&
          !town.allies[1].health && economy.fitted(2)==1,"Build the knight's chassis from three loads");
    Village partial;
    std::istringstream parts(town.save());
    check(partial.levels.read(parts,{},{},routes) && partial.save()==town.save() &&
          partial.supplies.economy().fitted(2)==1,"Keep individual components");
    auto bad=town.save();
    bad.replace(bad.find("FOUNDRY1"),16,"FOUNDRY1 0 3 4 3");
    std::istringstream damaged(bad);
    check(!partial.levels.read(damaged,{},{},routes) && partial.save()==town.save(),"Reject invalid component counts");
    supplies.update(300,town.bases,town.battle);
    check(!supplies.fitPart(0,town.allies,post) && !supplies.fitPart(5,town.allies,post) &&
          !supplies.replace(1,town.bases,town.allies) && !town.levels.buy({U::Squad,2}),
          "No cheap replacement, upgrade or invalid assembly");
    for (int slot : {2,4,3,1}) {
        for (int part=economy.fitted(slot);part<3;++part) {
            const int before=economy.ore(0), price=economy.partCost(slot,part);
            if (part==2) check(!supplies.fitPart(slot,town.allies,{}) && economy.ore(0)==before,
                               "No charge without a valid deployment point");
            check(supplies.fitPart(slot,town.allies,post) && economy.ore(0)==before-price &&
                  (town.allies[slot-1].health>0)==(part==2),"Only the heart activates a completed ally");
        }
        check(!economy.firstCompanionPending() && !supplies.fitPart(slot,town.allies,post),
              "Completing the first companion ends protection, with no duplicate purchases");
    }
    town.allies[1].health=0;
    check(supplies.replace(1,town.bases,town.allies) && town.save().find("FOUNDRY1")==std::string::npos,
          "Fallen companions use the regular replacement tariff, with no assembly record needed");
}

void checkVillageUpgrades() {
    checkStoryFoundry();
    checkVillagePacing();
    {
        Village town, restored;
        town.supplies.connectTrader(0,440);
        town.supplies.update(21,town.bases,town.battle);
        const auto& trader=town.supplies.economy().trade().merchant(0);
        check(trader.away() && trader.time>5,"The loaded trip exceeds the old route duration");
        std::stringstream save(town.save());
        const std::array<float,3> routes{440,44,44};
        check(restored.levels.read(save,{},{},routes) && restored.save()==town.save() &&
              restored.supplies.economy().trade().merchant(0).distance()==trader.distance(),
              "Restore detours before validating travel times and loading paid goods");
    }
    {
        Village prior;
        std::stringstream saved;
        saved<<"5 1 1 1 1 1\n5 2 3 4 5 6\n6 1 1 1 1 1 1\n10 1 1 2 2 3 3 4 4 5 5\n";
        prior.supplies.economy().writeHome(saved);
        const std::array<IsoBases::Placement,1> added{{{C::Tower,{},false}}};
        const auto initial=prior.save();
        check(!prior.levels.read(saved,{},added) && prior.save()==initial,
              "Reject old upgrade rows without depots before applying any levels");
    }
    {
        Village town;
        town.supplies.update(48,town.bases,town.battle);
        const auto& stocks=town.supplies.economy();
        const int before=stocks.ore(0);
        const std::array<IsoBases::Placement,4> projects{{
            {C::Mine,{},true,2},{C::Tower,{},true,1},{C::Mine,{},false},{C::Mine,{},true,1}}};
        const std::array lengths{192.f,96.f,288.f};
        std::size_t next=0;
        for (const auto& site:projects) {
            check(town.supplies.construct(site.kind,site.kind==C::Mine?lengths[next++]:0,site.base),
                  "Each village can fund its own projects");
            town.levels.addSite(site);
        }
        check(stocks.ore(0)==before-25 && stocks.ore(1)==50 && stocks.ore(2)==95,
              "Rival construction never uses the player's treasury");
        town.supplies.update(.5f,town.bases,town.battle);
        std::stringstream save;
        save<<town.save();
        stocks.writeRivals(save);
        Village loaded;
        check(loaded.levels.read(save,lengths,projects) && loaded.supplies.readRivals(save),
              "Resume interleaved construction while all three branches are being laid");
        const auto& restored=loaded.supplies.economy();
        check(loaded.levels.count(U::Village)==U::foundingSites+1 && loaded.levels.kind(U::foundingSites)==C::Mine &&
              loaded.battle.fighters().size()==15 && loaded.battle.fighters()[13].kind==C::Tower &&
              restored.village(5)==2 && restored.village(6)==0 && restored.village(7)==1 &&
              restored.trackProgress(5)==.25f && restored.trackProgress(6)==.5f &&
              restored.trackProgress(7)==stocks.trackProgress(7),
              "Rival towers stay hostile and each route keeps its owner and progress");
        for (int base : {0,1,2})
            check(restored.constructionPrice(C::Mine,base)==325,"Restore expansion prices per village");
        loaded.supplies.update(30,loaded.bases,loaded.battle);
        check(loaded.levels.buy({U::Village,U::foundingSites}) && restored.mineLevel(6)==2 && restored.mineLevel(5)==1,
              "Home upgrades skip rival mines");
        for (int i=0;i<2;++i) loaded.levels.updateRivals(35);
        check(restored.mineLevel(1)==2 && restored.mineLevel(2)==2 &&
              restored.mineLevel(5)==2 && restored.mineLevel(7)==2,"Rivals upgrade their own mines individually");
        TileModel land({});
        loaded.battle.strike(12,100,land);
        loaded.supplies.update(0,loaded.bases,loaded.battle);
        check(!restored.running(5) && restored.running(2) && restored.running(6) && restored.running(7) &&
              restored.orePerSecond(2)==8/VillageEconomy::deliverySeconds,
              "Destroying one rival mine stops exactly one cart and its income");
        loaded.battle.strike(2,100,land);
        loaded.supplies.update(0,loaded.bases,loaded.battle);
        check(!loaded.supplies.construct(C::Tower,0,1) && !restored.running(1) && !restored.running(7) &&
              restored.running(2),"A fallen hall ends local construction and deliveries");
    }
    Village home;
    auto& levels=home.levels;
    const auto& economy=home.supplies.economy();
    check(levels.effect({U::Squad,0}).find("0 > 1 TURMSCHUTZ")!=std::string::npos &&
          levels.effect({U::Village,3}).find("REICHWEITE 125 > 129")!=std::string::npos &&
          levels.effect({U::Village,3}).find("MAX. 1 > 2 SCHADEN")!=std::string::npos,
          "The upgrade menu distinguishes tower protection, range and maximum shot damage");
    check(!levels.buy({U::Squad,0}) && levels.level({U::Squad,0})==1,"No upgrades on credit");
    home.supplies.update(2000,home.bases,home.battle);
    levels.updateRivals(1000);
    check(home.battle.fighters()[0].level==1 && !levels.buy({U::Squad,-1}) &&
          !levels.buy({U::Village,U::foundingSites}) && !levels.buy({U::Trade,2}),"No free rival levels or locked purchases");
    for (int i=0;i<2;++i) {
        check(home.supplies.upgradeMarket(),"Reach the next trading route");
        home.supplies.update(100,home.bases,home.battle);
    }
    check(levels.effect({U::Squad,0}).starts_with("13 > 17 LP") && levels.effect({U::Squad,1}).starts_with("5 > 7 LP"),
          "Training previews use the separate hero and troop gains");
    check(levels.health({U::Squad,0})==std::pair{13,13} && levels.health({U::Village,0})==std::pair{10,10} &&
          levels.health({U::Village,1})==std::pair{7,7} && levels.health({U::Village,2})==std::pair{6,6} &&
          levels.health({U::Village,3})==std::pair{8,8},"Hero and building capacities match the combat model");
    const std::array<IsoBases::Placement,6> buildings{{
        {C::Tower,{},false},{C::Mine,{},false},{C::Wall,{64,32},false},{C::Wall,{96,48},false},
        {C::BuilderHut,{224,48},false},{C::Boathouse,{320,48},false}}};
    for (const auto& building : buildings) {
        check(home.supplies.construct(building.kind,180),"Construct every kind of additional home building");
        levels.addSite(building);
    }
    check(economy.constructionPrice(C::Wall)==9 && home.battle.wall(0).health==10 &&
          home.battle.wall(1).health==10,"Trade discount and initial wall strength");
    constexpr int hutSlot=U::foundingSites+4;
    check(levels.effect({U::Village,C::Depot}).find("900 > 870 MS")!=std::string::npos,
          "Preview the actual unloading time before buying the upgrade");
    constexpr int boatSlot=U::foundingSites+5;
    check(economy.constructionPrice(C::BuilderHut)==40 && levels.health({U::Village,hutSlot})==std::pair{8,8} &&
          buildings[4].buildingHalfWidth()==28,"The hut has its own cost, footprint and capacity");
    check(economy.constructionPrice(C::Boathouse)==40 && levels.health({U::Village,boatSlot})==std::pair{8,8} &&
          buildings.back().buildingHalfWidth()==28 && economy.constructionPrice(C::Boathouse,1)==50,
          "Only the player's boathouse receives the home market discount");
    check(!levels.buy({U::Village,U::foundingSites+1}),"Wait until the new line is laid");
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
                check(levels.price(target)>0 && levels.blocked(target).empty(),
                      "Free play offers a fourth level to every fighter and merchant");
            }
            if (tab==U::Village && i==3)
                check(home.battle.friendlyTowerLevel(1)==1 && economy.deliveryYield(5)==8,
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

    check(economy.depotLevel(0)==3,"Buying depot upgrades reaches the dispatch clock");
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
    check(restored.levels.read(in,lengths,buildings) && restored.save()==snapshot &&
          restored.supplies.economy().depotLevel(0)==3,
          "All levels including added structures and both rival villages round trip");

    home.supplies.update(60000,home.bases,home.battle);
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
            if (tab==U::Village && i==U::foundingSites+2)
                check(home.battle.wall(0).health==86 && home.battle.wall(1).health==18,
                      "Upgrading one wall to level twenty does not affect its neighbour");
            if (tab==U::Village && i==0) {
                const int treasury=economy.ore(1);
                levels.updateRivals(35);
                check(economy.ore(1)==treasury-240,"The rival pays the same level-four hall price");
                for (const auto& foe : home.battle.fighters())
                    check(foe.level==(foe.kind==C::Hall?4:3),"Advanced rival upgrades follow the same building type");
            }
            if (tab==U::Village && i==3)
                check(home.battle.friendlyTowerLevel(1)==3 && home.battle.friendlyTower(1).towerRange()==133 &&
                      home.battle.friendlyTower(0).towerRange()==201 && economy.mineLevel(5)==3,
                      "New sites keep their own ranks past the original cap");
        }
    }
    for (int i=0;i<100;++i) levels.updateRivals(35);
    check(economy.depotLevel(0)==20 && economy.depotLevel(1)==20 && economy.depotLevel(2)==20,
          "Rival depots use their own upgraded unloading speed");
    for (const auto& foe : home.battle.fighters())
        check(foe.level==(foe.isBuilding()?20:3),"Only enemy buildings follow advanced village upgrades");
    check(economy.deliveryYield(0)==63 && economy.deliveryYield(5)==63 &&
          economy.recruitPrice(0,C::Guard)==2,"All mines and the barracks keep their maximum bonuses");
    check(levels.level({U::Village,hutSlot})==20 && levels.health({U::Village,hutSlot})==std::pair{46,46} &&
          levels.effect({U::Village,hutSlot})=="290% REPARATURTEMPO","A fully developed hut speeds up its crew");
    check(levels.level({U::Village,U::infirmarySlot})==20 &&
          levels.effect({U::Village,U::infirmarySlot}).find("256")!=std::string::npos,
          "A fully developed infirmary extends treatment to 256 pixels");
    check(levels.level({U::Village,boatSlot})==20 && levels.effect({U::Village,boatSlot})=="220% FAHRTEMPO",
          "The sailing bonus reaches its final value at level twenty");
    check(levels.effect({U::Squad,1}).find("2 > 3 TURMSCHUTZ")!=std::string::npos &&
          levels.effect({U::Village,3})=="REICHWEITE 201   MAX. 4 SCHADEN   790 MS",
          "Show final protection, range, damage and firing interval");
    const auto finalState=home.save();
    Village resumed;
    for (int row : {0,1,2,3}) {
        auto invalid=finalState;
        std::size_t start=0;
        for (int j=0;j<row;++j) start=invalid.find('\n',start)+1;
        start=invalid.find(' ',start)+1;
        if (row==2) start=invalid.find(' ',start)+1; // merchant
        invalid.replace(start,invalid.find(' ',start)-start,row==1?"21":"7");
        std::istringstream bad(invalid);
        check(!resumed.levels.read(bad,lengths,buildings) && resumed.save()==original,
              "Invalid structure and rival ranks cannot partially overwrite the current game");
    }
    std::istringstream full(finalState);
    check(resumed.levels.read(full,lengths,buildings) && resumed.save()==finalState &&
          resumed.battle.friendlyTower(0).towerRange()==201 && resumed.battle.friendlyTower(1).towerRange()==201,
          "All buildings at level twenty survive a save and reload");
    home.supplies.update(6000,home.bases,home.battle);
    levels.setStoryProgress(false,0);
    for (int rank=3;rank<6;++rank) {
        const auto balance=economy.ore(0);
        for (auto target : {U::Target{U::Squad,0},U::Target{U::Squad,1},U::Target{U::Trade,1}})
            check(levels.available(target)==rank && !levels.blocked(target).empty() &&
                  !levels.buy(target) && economy.ore(0)==balance,
                  "Story milestones protect the whole squad and merchants without charging ore");
        levels.setStoryProgress(true,rank-3);
        for (auto tab : {U::Squad,U::Trade}) {
            for (int i=tab==U::Squad?0:1;i<levels.count(tab);i+=tab==U::Squad?1:2) {
                const U::Target target{tab,i};
                const int before=economy.ore(0), price=levels.price(target);
                check(price>0 && levels.buy(target) && levels.level(target)==rank+1 &&
                      economy.ore(0)==before-price,"Each milestone grants exactly one more paid upgrade");
            }
        }
    }
    for (int i=0;i<10;++i) levels.updateRivals(35);
    for (const auto& foe : home.battle.fighters())
        check(foe.level==(foe.isBuilding()?20:6),"Rivals can train without losing building levels");
    check(!levels.buy({U::Squad,0}) && !levels.buy({U::Trade,1}) && levels.price({U::Squad,0})==0,
          "Neither heroes nor merchants can exceed six");
    home.allies[0].health=0;
    check(home.supplies.replace(0,home.bases,home.allies) && home.allies[0].level==6 &&
          home.allies[0].health==15,"A replacement inherits the awakened post");
    Village awake;
    std::istringstream saved(home.save());
    check(awake.levels.read(saved,lengths,buildings) && awake.save()==home.save(),
          "All six levels survive a round trip including merchants and rival troops");
}
