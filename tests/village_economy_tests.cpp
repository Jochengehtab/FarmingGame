#include <cstdio>
#include <cstdlib>
#include "game/model/village_economy.h"

static void require(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
}

void checkVillageEconomy() {
    using C = StrategyCampaign;
    using Economy = VillageEconomy;
    std::array<Economy::Buildings,3> sites{};
    sites.fill({true,true,true});
    Economy economy;
    economy.update(1.2f,sites);
    require(economy.ore(0)==0 && economy.deliveryProgress(0)==0.5f, "No ore before the first delivery");
    sites[1].mine=false;
    sites[2].workshop=false;
    economy.update(10.8f,sites);
    require(economy.ore(0)==30 && economy.ore(1)==0 && economy.ore(2)==0,
            "Deliveries require a mine and a receiving barracks in the same village");
    require(!economy.recruit(1,C::Worker) && !economy.recruit(2,C::Guard),
            "A purchase needs local funds and a working barracks");
    require(economy.recruit(0,C::Worker) && economy.ore(0)==15 && !economy.recruit(0,C::Blade),
            "Worker price and insufficient funds are enforced");
    require(economy.ore(0)==15 && economy.ore(2)==0, "Failed purchases leave balances intact");

    sites[0].hall=false;
    sites[1].mine=true;
    sites[2].workshop=true;
    economy.update(1.2f,sites);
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

    sites.fill({true,true,true});
    economy.update(24.0f,sites);
    for (auto kind : {C::Hall,C::Workshop,C::Mine,C::Tower,C::Depot,C::DarkMarshal})
        require(!economy.recruit(0,kind), "Buildings and the marshal cannot be bought as troops");
    require(economy.ore(0)==75 && !economy.recruit(-1,C::Blade) && !economy.recruit(3,C::Worker),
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
    require(route.cart(0).position==1 && route.ore(0)==6, "Unload at the barracks");
    route.update(0.6f,sites);
    require(route.cart(0).position>0 && route.cart(0).position<1 && route.cart(0).load==0,
            "The cart returns empty");
    route.update(0.48f,sites);
    require(route.cart(0).position==0 && route.cart(0).load>0 && route.cart(0).load<1,
            "Load the next batch at the mine");
    route.update(0.72f,sites);
    require(std::abs(route.cart(0).position-0.5f)<0.001f && route.cart(0).load==1 && route.ore(0)==6,
            "A full cart follows the same track back");
    route.update(0.6f,sites);
    require(route.ore(0)==12 && route.cart(0).position==1, "Each arrival credits one load");
    sites[0].workshop=false;
    route.update(15,sites);
    require(route.ore(0)==12 && route.deliveryProgress(0)==0, "A broken route preserves stored ore");
    sites[0].workshop=true;

    Economy missing;
    missing.disconnect(0);
    missing.update(10,sites);
    require(missing.ore(0)==0 && missing.trackProgress(0)==0 && missing.ore(1)==24,
            "An unconnected starting mine cannot deliver invisible cargo");

    Economy extension;
    extension.update(0,sites);
    require(!extension.construct(C::Mine,192) && extension.routeCount()==3,"No construction on credit");
    extension.update(24,sites);
    require(!extension.construct(C::Mine,0) && !extension.construct(C::Blade) && extension.ore(0)==60,
            "An invalid connection or building costs nothing");
    require(extension.construct(C::Mine,192) && extension.ore(0)==35 &&
            extension.construct(C::Mine,288) && extension.ore(0)==10,"Each new mine pays once");
    extension.update(1,sites);
    require(extension.trackProgress(3)==0.5f && extension.trackProgress(4)<0.5f &&
            extension.cart(3).load==0 && extension.ore(0)==10,"No cargo during track construction");
    extension.update(2,sites);
    require(extension.trackProgress(4)==1 && extension.cart(3).load==1 && extension.cart(4).position==0 &&
            extension.ore(0)==16,"Independent lines use only time left after construction");
    extension.update(1.4f,sites);
    require(extension.ore(0)==22 && extension.cart(3).position==1 && extension.ore(1)==66,
            "A new line credits its own arrival without affecting another village");
    extension.update(1.48f,sites);
    require(extension.ore(0)==34 && extension.cart(4).position==1, "The longer line takes 2.88 seconds after construction");
    extension.update(0.92f,sites);
    require(extension.ore(0)==40 && extension.ore(2)==72,"Both new carts and the original deliver independently");

    require(!extension.construct(C::Tower) && extension.ore(0)==40,"A tower needs the full price");
    extension.update(0.4f,sites);
    require(extension.construct(C::Tower) && extension.ore(0)==1 && extension.routeCount()==5,
            "Building a tower costs 45 ore and does not create another cart");

    Economy frames;
    for (int i=0;i<720;++i) frames.update(1.0f/60,sites);
    require(frames.ore(0)==30 && frames.ore(1)==30 && frames.ore(2)==30,
            "Small frame updates and batched updates yield the same ore");
}
