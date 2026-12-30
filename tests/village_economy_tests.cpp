#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/model/village_economy.h"
#include "game/model/village_supplies.h"

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

static void checkVillageExports() {
    using C=StrategyCampaign;
    using Phase=VillageTrade::Shipment;
    constexpr SDL_FPoint home{240,450}, door{640,820};
    SkeletonEncounter battle;
    battle.defend(home);
    battle.addBuilding(door,C::Hall,35,4);
    VillageSupplies supplies;
    IsoBases bases;
    for (auto k:{C::Hall,C::Workshop,C::Mine,C::Depot}) bases.buildings.push_back({k,home,false});
    supplies.connectTrader(0,44);
    supplies.update(0,bases,battle);
    const auto& economy=supplies.economy();
    const auto& trade=economy.trade();
    require(!supplies.negotiate(4,battle) && !battle.allied(4),"No credit for peace");
    supplies.update(160,bases,battle);
    const int start=economy.ore(0);
    require(!supplies.negotiate(0,battle) && !supplies.negotiate(3,battle) && !supplies.tradeWith(0,4,battle) &&
            economy.ore(0)==start,"A standing partner hall and a treaty are mandatory");
    require(supplies.negotiate(4,battle) && !supplies.negotiate(4,battle) &&
            economy.ore(0)==start-VillageTrade::treatyCost && economy.ore(4)==VillageTrade::treatyCost &&
            !battle.allied(3),"Transfer the treaty price once to the chosen village");
    const int stock=trade.goods(0), wallet=economy.ore(0), price=VillageTrade::price(4,0);
    require(!supplies.tradeWith(2,4,battle) && supplies.tradeWith(0,4,battle) &&
            supplies.dispatch(0,1000,battle) && !supplies.dispatch(0,1000,battle) &&
            trade.goods(0)==stock-VillageTrade::loads[0],"Only unlocked merchants can reserve one export load");
    require(!supplies.advanceShipment(0,8,battle) &&
            !supplies.advanceShipment(0,2,battle) &&
            trade.shipment(0).phase==Phase::Inbound && economy.ore(4)==VillageTrade::treatyCost-price &&
            economy.ore(0)==wallet,"The buyer pays at exchange, the village awaits the return");
    std::stringstream save;
    economy.writeHome(save);
    economy.writeRivals(save);
    VillageEconomy restored;
    restored.connectTrader(0,44);
    require(restored.readHome(save,{}) && restored.readRivals(save) &&
            restored.trade().shipment(0).position==8 && restored.trade().shipment(0).phase==Phase::Inbound,
            "Save an already paid shipment on the road");
    require(supplies.tradeWith(0,4,battle) && supplies.advanceShipment(0,8,battle) &&
            !supplies.advanceShipment(0,8,battle) && economy.ore(0)==wallet+price &&
            economy.ore(4)==VillageTrade::treatyCost-price && !trade.shipment(0).base,
            "Stop after this return without duplicating either payment");

    VillageTrade poor;
    poor.connect(0,44);
    int buyer=0, seller=40;
    poor.update(5,seller);
    require(poor.assign(0,1) && poor.dispatch(0,1000),"Send a full grain load");
    poor.advance(0,8,buyer,seller);
    poor.advance(0,2,buyer,seller);
    require(poor.shipment(0).phase==Phase::Selling && poor.assign(0,1),"No sale on credit");
    poor.advance(0,1,buyer,seller);
    require(poor.shipment(0).phase==Phase::Unsold && !poor.advance(0,8,buyer,seller) &&
            !poor.shipment(0).base && poor.goods(0)==4 && buyer==0 && seller==34,
            "Stopping at an insolvent village returns the goods");
    std::istringstream invalid("EXPORT1 5 1 1 240 450 0");
    require(!poor.read(invalid) && poor.goods(0)==4,"Reject invalid export destinations atomically");

    VillageTrade city;
    std::istringstream emptyCity("4 0 1 0 0 0 1 0 0 0 1 0 0");
    for (int i=0;i<3;++i) city.connect(i,44);
    require(city.read(emptyCity),"Start with an empty trade city");
    std::array<int,3> customers{5000,5000,5000};
    int purse=1000;
    for (int i=0;i<3;++i)
        require(city.assign(i,i+1) && !city.assign(i,4),"One destination per carrier");
    for (int tick=0;tick<2400;++tick) {
        city.update(.25,purse);
        for (int i=0;i<3;++i) {
            city.dispatch(i,8400);
            city.advance(i,.25,customers[i],purse);
        }
    }
    for (int i=0;i<3;++i) require(customers[i]<=5000-2*VillageTrade::price(i+1,i),
        "All three export routes repeat while sharing the supply chain with local workshops");
}

void checkVillageEconomy() {
    checkVillageExports();
    using C = StrategyCampaign;
    using Economy = VillageEconomy;
    std::array<Economy::Buildings,VillageRoster::villageCount> sites{};
    sites.fill({true,true,true,true});
    Economy economy;
    economy.update(1.2f,sites);
    require(economy.ore(0)==0 && economy.deliveryProgress(0)==0.5f, "No ore before the first delivery");
    require(economy.orePerSecond(0)==2.5,"Show the sustained rate before the first load arrives");
    sites[1].mine=false;
    sites[2].depot=false;
    economy.update(10.8f,sites);
    require(economy.trackProgress(0)==1 && !economy.trackProgress(1) && !economy.trackProgress(2),
            "Remove the rail bed when either endpoint falls, only in the affected villages");
    require(economy.ore(0)==30 && economy.ore(1)==0 && economy.ore(2)==0,
            "Deliveries require a mine and an ore depot in the same village");
    require(!economy.recruit(1,C::Worker) && !economy.recruit(2,C::Guard),
            "A purchase needs local funds and a working barracks");
    require(economy.recruit(0,C::Worker) && economy.ore(0)==15 && !economy.recruit(0,C::Blade),
            "Worker price and insufficient funds are enforced");
    require(economy.ore(0)==15 && economy.ore(2)==0, "Failed purchases leave balances intact");

    sites[0].hall=false;
    sites[1].mine=true;
    sites[2].depot=true;
    economy.update(1.2f,sites);
    require(economy.trackProgress(0)==1 && economy.trackProgress(1)==1 && economy.trackProgress(2)==1,
            "The town hall gates income, not the physical track between intact buildings");
    require(economy.orePerSecond(0)==0 && economy.orePerSecond(1)==2.5,
            "The local rate stops with the hall and excludes rival mines");
    require(!economy.canRecruit(0,C::Worker) && economy.deliveryProgress(0)==0,
            "A lost house stops spending and collection");
    for (int base : {1,2}) {
        require(economy.ore(base)==0 && economy.deliveryProgress(base)==0.5f && economy.cart(base).position<0.5f,
                "An interrupted delivery restarts at the mine");
    }
    economy.update(10.8f,sites);
    sites[2].mine=false;
    economy.update(0,sites);
    require(economy.recruit(2,C::Archer) && economy.ore(2)==0, "A village may spend stored ore after losing its mine");
    require(economy.ore(0)==15 && economy.recruit(1,C::Guard), "Both restored routes deliver their own ore");

    sites.fill({true,true,true,true});
    economy.update(24.0f,sites);
    for (auto kind : {C::Hall,C::Workshop,C::Mine,C::Tower,C::Depot,C::DarkMarshal})
        require(!economy.recruit(0,kind), "Buildings and the marshal cannot be bought as troops");
    require(economy.ore(0)==75 && !economy.recruit(-1,C::Blade) && !economy.recruit(5,C::Worker),
            "Reject invalid purchases without charging a village");
    for (auto kind : {C::Blade,C::Shield,C::Spark,C::Guard,C::Archer,C::Scout,C::Bee,C::Dragonfly})
        require(Economy::price(kind)==30 && economy.canRecruit(1,kind), "Ordinary troops share the campaign price");

    Economy route;
    require(route.cart(0).position==0 && route.cart(0).load==0, "Start at the mine");
    route.update(2.0f,sites);
    require(route.cart(0).position<0.9f && route.ore(0)==0, "The slower cart is still en route after two seconds");
    route.update(0.39f,sites);
    require(route.cart(0).position>0.98f && route.cart(0).load==1 && route.ore(0)==0,
            "Ore remains on board until arrival");
    route.update(0.01f,sites);
    require(route.cart(0).position==1 && route.ore(0)==6, "Unload at the depot");
    route.update(0.45f,sites);
    require(route.cart(0).position==1 && std::abs(route.cart(0).unloading-.5f)<.001f,
            "The cart stays at the door until unloading finishes");
    route.update(.45f+.456f,sites);
    require(route.cart(0).position>0 && route.cart(0).position<1 && route.cart(0).load==0,
            "The cart returns empty");
    route.update(0.48f,sites);
    require(route.cart(0).position==0 && route.cart(0).load>0 && route.cart(0).load<1,
            "Load the next batch at the mine");
    route.update(0.72f,sites);
    require(std::abs(route.cart(0).position-0.5f)<0.001f && route.cart(0).load==1 && route.ore(0)==12,
            "The longer depot stop does not delay production while a full cart travels back");
    route.update(0.6f,sites);
    require(route.ore(0)==12 && route.cart(0).position==1, "The second stop does not credit the same load twice");
    double previous=0;
    for (int level=1;level<=BuildingLevels::maximum;++level) {
        Economy test;
        test.setDepotLevel(0,level);
        const float stop=BuildingLevels::unloadMs(level)/1000.f;
        test.update(2.4f+stop-.01f,sites);
        require(test.cart(0).position==1 && test.cart(0).unloading>.95f &&
                test.orePerSecond(0)>previous && test.orePerSecond(1)==2.5,
                "Each depot upgrade shortens the stop and improves only its village's rate");
        previous=test.orePerSecond(0);
        test.update(.02f,sites);
        require(test.cart(0).position<1 && test.cart(0).load==0 && test.cart(0).unloading<0,
                "The empty cart leaves at the advertised time");
    }
    Economy midLift;
    midLift.update(2.85f,sites);
    const auto phase=midLift.cart(0).unloading;
    midLift.setDepotLevel(0,20);
    require(midLift.cart(0).unloading==phase,"Upgrading a working crane preserves its stroke");
    midLift.update(.17f,sites);
    require(midLift.cart(0).position<1 && midLift.cart(1).position==1,
            "The improved crane speeds up the unfinished half of a lift");
    sites[0].depot=false;
    route.update(15,sites);
    require(route.ore(0)==12 && route.deliveryProgress(0)==0, "A broken route preserves stored ore");
    sites[0].depot=true;

    Economy missing;
    missing.disconnect(0);
    missing.update(10,sites);
    require(missing.ore(0)==0 && missing.trackProgress(0)==0 && missing.ore(1)==24,
            "An unconnected starting mine cannot deliver invisible cargo");

    Economy harbours;
    harbours.update(0,sites);
    require(!harbours.construct(C::Boathouse,0,1),"No rival boathouse on credit");
    harbours.update(48,sites);
    const auto homeOre=harbours.ore(0);
    for (int base:VillageRoster::rivals) {
        const auto before=harbours.ore(base);
        require(harbours.construct(C::Boathouse,0,base) && harbours.ore(base)==before-50 &&
                harbours.ore(0)==homeOre && harbours.routeCount()==5,
                "Pay the full harbour cost locally without touching the player's stock or mine routes");
    }

    Economy extension;
    extension.update(0,sites);
    require(!extension.construct(C::Mine,192) && extension.routeCount()==5,"No construction on credit");
    extension.update(144,sites);
    require(!extension.construct(C::Mine,0) && !extension.construct(C::Blade) && extension.ore(0)==360,
            "An invalid connection or building costs nothing");
    require(extension.constructionPrice(C::Mine)==25 && extension.construct(C::Mine,192) && extension.ore(0)==335 &&
            extension.constructionPrice(C::Mine)==325 && extension.construct(C::Mine,288) && extension.ore(0)==10,
            "Each new mine pays the quoted price, even with the previous branch still being laid");
    require(extension.constructionPrice(C::Mine)==1225 && !extension.construct(C::Mine,192) &&
            extension.routeCount()==7 && extension.ore(0)==10 && extension.constructionPrice(C::Mine,1)==25,
            "An unaffordable branch costs nothing and the other villages keep their starting prices");
    extension.update(1,sites);
    require(extension.orePerSecond(0)==2.5,"Unfinished tracks add no production");
    auto damaged=extension;
    damaged.destroyMine(0,1);
    damaged.update(0,sites);
    require(!damaged.trackProgress(5) && damaged.trackProgress(6)>0 && damaged.running(0),
            "A destroyed mine loses its unfinished track and leaves other branches alone");
    sites[0].depot=false;
    damaged.update(0,sites);
    require(!damaged.trackProgress(0) && !damaged.trackProgress(6) && damaged.trackProgress(1)==1,
            "Depot loss removes every local spur, including unfinished construction");
    sites[0].depot=true;
    require(extension.trackProgress(5)==0.5f && extension.trackProgress(6)<0.5f &&
            extension.cart(5).load==0 && extension.ore(0)==10,"No cargo during track construction");
    extension.update(2,sites);
    require(extension.trackProgress(6)==1 && extension.cart(5).load==1 && extension.cart(6).position==0 &&
            extension.ore(0)==16,"Independent lines use only time left after construction");
    extension.update(1.4f,sites);
    require(std::abs(extension.orePerSecond(0)-(5+6/2.88))<1e-6,
            "Each active home mine contributes its own yield divided by its trip duration");
    require(extension.ore(0)==22 && extension.cart(5).position==1 && extension.ore(1)==366,
            "A new line credits its own arrival without affecting another village");
    extension.update(1.48f,sites);
    require(extension.ore(0)==34 && extension.cart(6).position==1, "The longer line takes 2.88 seconds after construction");
    extension.update(0.92f,sites);
    require(extension.ore(0)==40 && extension.ore(2)==372,"Both new carts and the original deliver independently");

    require(!extension.construct(C::Tower) && extension.ore(0)==40,"A tower needs the full price");
    extension.update(0.4f,sites);
    require(extension.construct(C::Tower) && extension.ore(0)==1 && extension.routeCount()==7,
            "Building a tower costs 45 ore and does not create another cart");

    Economy frames;
    for (int i=0;i<720;++i) frames.update(1.0f/60,sites);
    require(frames.ore(0)==30 && frames.ore(1)==30 && frames.ore(2)==30,
            "Small frame updates and batched updates yield the same ore");

    Economy trade;
    for (int i=0;i<3;++i) trade.connectTrader(i,44);
    const auto& market=trade.trade();
    const auto& mill=market.merchant(0);
    trade.update(12,sites);
    trade.update(2.4f,sites);
    require(!mill.away() && trade.ore(0)==36 && !trade.upgradeMarket() && !trade.toggleTrader(1),
            "The reserve is protected, locked routes cannot trade and an unfunded upgrade is free");
    trade.update(0.5f,sites);
    require(mill.distance()==22 && trade.ore(0)==30 && !market.goods(0),"Load ore just once on departure");
    trade.update(0.6f,sites);
    require(mill.atMarket() && mill.distance()==44 && trade.toggleTrader(0),"Stop at the mill to barter");
    trade.update(2.2f,sites);
    require(mill.returning() && !market.goods(0),"Inbound goods are not available for spending yet");
    trade.update(0.2f,sites);
    require(mill.delivered() && market.goods(0)==4,"Deliver the entire load at the house");
    trade.update(15,sites);
    require(!mill.away() && mill.deliveries==1 && market.goods(0)==4 && trade.toggleTrader(0),
            "Pausing lets the trader finish the current trip but prevents another");
    trade.update(3.5f,sites);
    int before=trade.ore(0);
    require(market.goods(0)==8 && trade.upgradeMarket() && trade.ore(0)==before-35 && !market.goods(0)
            && !trade.upgradeMarket() && market.level()==2,"Market consumes both required resources once");
    require(trade.recruitPrice(0,C::Blade)==25 && trade.recruitPrice(1,C::Blade)==30
            && trade.recruit(0,C::Blade) && trade.ore(0)==before-60,"Market discount is for home troops only");
    trade.update(65,sites);
    require(market.goods(1)>=9 && market.goods(1)<=VillageTrade::capacity && trade.upgradeMarket()
            && market.level()==3,"Sawmill spends grain and supplies wood for the guild");
    before=trade.ore(0);
    require(trade.constructionPrice(C::Tower,1)==45 && trade.constructionPrice(C::Mine,2)==25 &&
            !trade.construct(C::Tower,0,5) && !trade.construct(C::BuilderHut,0,2),
            "Only the home village receives guild discounts and can hire builders");
    require(trade.constructionPrice(C::Tower)==35 && trade.construct(C::Mine,180) && trade.ore(0)==before-15 &&
            trade.constructionPrice(C::Mine)==315,
            "Guild building prices are charged at construction");
    trade.update(80,sites);
    before=trade.ore(0);
    const auto tools=market.goods(2);
    require(tools>=4 && trade.upgradeMarket() && market.complete() && !market.goods(2)
            && trade.ore(0)==before-120+(tools-4)*VillageTrade::salePrice && !trade.upgradeMarket(),
            "The trading town sells surplus tools only after paying for the final upgrade");
    before=trade.ore(0);
    require(std::abs(trade.orePerSecond(0)-16/2.4)<1e-6 && trade.orePerSecond(1)==2.5,
            "Count the trading bonus for local mines without counting individual sales");
    const auto oldSales=market.merchant(2).deliveries;
    const auto rival=trade.ore(1);
    if (mill.enabled) trade.toggleTrader(0);
    trade.update(12,sites);
    const int sales=market.merchant(2).deliveries-oldSales;
    require(sales>0 && trade.ore(0)==before+80+sales*VillageTrade::salePrice && trade.ore(1)==rival+30,
            "Only completed tool sales and the two improved home mines credit the home stock");
    Economy town;
    for (int i=0;i<3;++i) town.connectTrader(i,44);
    std::stringstream district;
    trade.writeHome(district);
    require(town.readHome(district,std::array{180.f}) && town.trade().complete() &&
            town.trade().goods(1)==market.goods(1) && town.ore(0)==trade.ore(0) && town.ore(1)==0,
            "The town, stock and upgrades persist independently of enemy treasuries");

    VillageTrade early, visited;
    std::stringstream timber;
    require(early.storeWood(),"Workers can gather wood before the first market upgrade");
    early.write(timber);
    require(visited.read(timber) && visited.goods(1)==1 && !visited.unlocked(1),
            "Harvested wood persists without unlocking the sawmill");

    VillageTrade storage;
    storage.connect(0,44);
    int balance=100;
    storage.update(100,balance);
    require(storage.full(0) && storage.goods(0)==24 && balance==64 && !storage.merchant(0).away(),
            "A full warehouse stops dispatches without wasting ore");
    require(!storage.toggle(-1) && !storage.toggle(3),"Invalid trade route indices are rejected");

    storage.connect(1,44);
    balance=100;
    require(storage.upgrade(balance),"Unlock the sawmill with the grain in storage");
    storage.update(.5,balance);
    require(storage.merchant(1).away(),"A paid timber delivery is on its way");
    for (int i=0;i<storage.storage(1)-storage.yield(1);++i)
        require(storage.storeWood(),"Felling trees can fill the free space in storage");
    require(!storage.storeWood(),"Harvests cannot consume space promised to a merchant");
    storage.update(4,balance);
    require(storage.goods(1)==storage.storage(1),"The full load arrives without losing cut timber");

    Economy journey, loaded;
    for (auto* ledger : {&journey,&loaded}) {
        ledger->connectTrader(0,44);
        ledger->update(0,sites);
    }
    journey.update(17.5f,sites);
    require(journey.trade().merchant(0).returning() && journey.toggleTrader(0) && journey.construct(C::Mine,192),
            "Save during the return trip and track construction");
    const std::array lengths{192.f};
    std::stringstream save;
    journey.writeHome(save);
    require(loaded.readHome(save,lengths) && loaded.ore(0)==journey.ore(0) && !loaded.trade().merchant(0).enabled,
            "Reload the local stock and a paid trip with further departures on hold");
    loaded.update(0.5f,sites);
    require(loaded.trade().goods(0)==4 && loaded.trackProgress(5)==0.25f,
            "An unfinished load and an unfinished line resume from the saved time");
    Economy unloading;
    unloading.connectTrader(0,44);
    std::stringstream again;
    loaded.writeHome(again);
    require(unloading.readHome(again,lengths),"Reload after credit");
    unloading.update(12,sites);
    loaded.update(12,sites);
    require(unloading.trade().goods(0)==4 && unloading.ore(0)==loaded.ore(0),
            "Reloading while unloading never credits the same cargo twice");
    std::ostringstream legacy;
    legacy<<"12\n";
    VillageTrade{}.write(legacy);
    legacy<<"1.2 1\n";
    std::istringstream old(legacy.str());
    Economy resumed;
    require(!resumed.readHome(old,{}) && resumed.ore(0)==0,"Production clocks are mandatory");
    for (auto suffix : {"PRODUCTION1", "PRODUCTION1 -1", "PRODUCTION1 2.4"}) {
        std::istringstream invalid(legacy.str()+suffix);
        require(!resumed.readHome(invalid,{}) && resumed.ore(0)==0,"Reject corrupt production clocks atomically");
    }
    Economy corrupt;
    std::istringstream bad("999 4 25 1 0 0");
    require(!corrupt.readHome(bad,{}) && corrupt.ore(0)==0 && corrupt.trade().level()==1,
            "Reject invalid inventories without partially applying the save");
}
