#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/model/village_economy.h"

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void levelEconomyTests() {
    using C = StrategyCampaign;
    std::array<VillageEconomy::Buildings,VillageRoster::villageCount> sites{};
    sites.fill({true,true,true,true});
    VillageEconomy council;
    council.update(24,sites);
    const int normal=council.recruitPrice(0,C::Blade);
    council.setVillageLeader(true);
    council.setVillageLeader(true);
    require(council.recruitPrice(0,C::Blade)==normal-3 && council.recruitPrice(1,C::Blade)==normal &&
            council.recruit(0,C::Blade) && council.ore(0)==60-(normal-3),
            "The elected leader's discount is applied once to home replacements at checkout");
    council.setVillageLeader(false);
    require(council.recruitPrice(0,C::Blade)==normal,"Restarting the story restores standard prices");
    VillageEconomy village;
    village.update(24,sites);
    require(village.payForUpgrade(1,12) && village.ore(1)==48 && village.ore(0)==60 &&
            !village.payForUpgrade(1,49) && !village.payForUpgrade(1,-1) && !village.payForUpgrade(5,1) &&
            village.ore(1)==48,"Upgrades debit only the local stock and reject invalid prices");
    sites[1].workshop=false;
    village.update(0,sites);
    require(!village.payForUpgrade(1,20) && village.ore(1)==48,"A ruined barracks blocks upgrades");
    sites[1].workshop=true;
    require(village.construct(C::Mine,96),"Build a mine with its own upgrade level");
    village.setHallLevel(0,2);
    village.setMineLevel(5,3);
    village.setMineLevel(1,2);
    village.setHallLevel(1,3);
    village.setMineLevel(0,21);
    require(village.deliveryYield(0)==7 && village.deliveryYield(1)==10 &&
            village.deliveryYield(2)==6 && village.deliveryYield(5)==11,
            "The hall boosts all local mines and a mine upgrade boosts just one cart");
    village.update(3.4f,sites);
    require(std::abs(village.orePerSecond(0)-7.5)<1e-6,"The rate includes hall and individual mine upgrades");
    require(village.ore(0)==53 && village.ore(1)==58 && village.ore(2)==66,
            "Upgrade bonuses apply at the original arrival times");
    village.setWorkshopLevel(1,2);
    require(village.recruitPrice(1,C::Worker)==12 && village.recruitPrice(2,C::Worker)==15 &&
            !village.recruit(1,C::DarkMarshal) && village.recruit(1,C::Blade) && village.ore(1)==31,
            "The barracks discount only applies to recruitable local posts");

    VillageEconomy trade;
    trade.connectTrader(0,88);
    trade.update(14.9f,sites);
    const auto& market=trade.trade();
    const auto& trader=market.merchant(0);
    trade.setMerchantLevel(0,2);
    require(std::abs(trader.distance()-22)<0.001 && std::abs(trader.speed()-52.8)<0.001,
            "A faster trader stays at the same outbound location");
    trade.update(static_cast<float>(trader.travel()-trader.time+0.2),sites);
    trade.setMerchantLevel(0,3);
    trade.setPostLevel(0,2);
    require(trader.atMarket() && std::abs(trader.time-trader.travel()-0.2)<0.001 &&
            market.yield(0)==5 && market.yield(1)==3,"An upgrade preserves time spent bartering");
    trade.update(1.7f,sites);
    const double position=trader.distance();
    trade.setMerchantLevel(0,2);
    require(trader.returning() && std::abs(trader.distance()-position)<0.001,
            "The return leg also preserves the trader's position");
    std::stringstream save;
    trade.writeHome(save);
    VillageEconomy loaded;
    loaded.connectTrader(0,88);
    loaded.setMerchantLevel(0,2);
    loaded.setPostLevel(0,2);
    require(loaded.readHome(save,{}) && std::abs(loaded.trade().merchant(0).distance()-position)<0.001,
            "Loading an upgraded trader keeps the same location and contract");
    for (int level=3;level<=FigureLevels::maximum;++level) {
        loaded.setMerchantLevel(0,level);
        const auto& returning=loaded.trade().merchant(0);
        require(returning.returning() && returning.level==level && std::abs(returning.distance()-position)<0.001,
                "Each new training step preserves the return trip");
    }
    loaded.update(1.2f,sites);
    loaded.setMerchantLevel(0,3);
    require(loaded.trade().merchant(0).delivered() && loaded.trade().goods(0)==5 &&
            loaded.trade().lastLoad(0)==5,"Changing speed at home preserves the completed delivery");
    loaded.update(12,sites);
    loaded.setWorkshopLevel(0,3);
    require(loaded.upgradeMarket() && loaded.recruitPrice(0,C::Worker)==4,
            "Barracks and market discounts stack");
    loaded.connectTrader(1,44);
    loaded.connectTrader(2,44);
    loaded.setPostLevel(1,2);
    loaded.update(55,sites);
    require(loaded.trade().lastLoad(1)==4 && loaded.upgradeMarket(),"The upgraded sawmill supplies the guild");
    loaded.setPostLevel(2,3);
    loaded.update(65,sites);
    require(loaded.trade().lastLoad(2)==3 && loaded.upgradeMarket(),"The upgraded smith supplies three tools");
    loaded.setHallLevel(0,3);
    loaded.setMineLevel(0,3);
    require(loaded.deliveryYield(0)==14 && loaded.deliveryYield(1)==6,
            "The trading town bonus stacks with both upgrades at home only");

    {
        VillageTrade shop;
        shop.connect(0,88);
        int purse=100;
        shop.update(1,purse);
        const auto& courier=shop.merchant(0);
        shop.connect(0,132,55);
        require(courier.away() && !courier.returning() && courier.distance()==55,
                "A paid outbound trip resumes at the nearest point of the new route");
        shop.update(courier.travel()-courier.time+.25,purse);
        shop.connect(0,176,176);
        require(courier.atMarket() && std::abs(courier.time-courier.travel()-.25)<1e-6,
                "A detour preserves bartering progress");
        shop.update(VillageTrade::exchange,purse);
        shop.connect(0,88,22);
        require(courier.returning() && std::abs(courier.distance()-22)<1e-6,
                "A shorter trip keeps the returning load on its way home");
        shop.update(.75,purse);
        shop.connect(0,220,0);
        require(courier.delivered() && std::abs(courier.time-courier.arrival()-.25)<1e-6 &&
                courier.deliveries==1 && shop.goods(0)==4 && purse==94,
                "Moving the road while unloading neither charges nor delivers twice");
        shop.update(1.2,purse);
        shop.connect(0,88,0);
        shop.update(.1,purse);
        require(courier.away() && purse==88,"Rejoining at the home door cannot trigger another purchase");
    }

    VillageTrade mill;
    mill.connect(0,44);
    int ore=100;
    mill.update(23.5,ore);
    mill.setPostLevel(0,3);
    std::stringstream returning;
    mill.write(returning);
    require(mill.goods(0)==20 && mill.merchant(0).away() && mill.read(returning),
            "An in-flight post upgrade keeps the original storage reservation across reload");
    mill.update(3.0,ore);
    require(mill.lastLoad(0)==4 && mill.goods(0)==24 && mill.full(0) && ore==64,
            "A larger load never overfills the store or charges for another trip");

    VillageTrade expanded;
    ore=100;
    expanded.connect(0,44);
    expanded.update(4,ore);
    expanded.setPostLevel(0,20);
    expanded.setPostLevel(0,21);
    expanded.setMerchantLevel(0,FigureLevels::maximum+1);
    expanded.update(5,ore);
    std::stringstream inventory;
    expanded.write(inventory);
    require(expanded.goods(0)==27 && expanded.lastLoad(0)==23 && expanded.merchant(0).level==1 &&
            expanded.read(inventory) && expanded.upgrade(ore),
            "A high-level post can still supply the market with a partially filled store");
}
