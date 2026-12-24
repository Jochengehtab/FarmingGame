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
    economy.update(1.0f,sites);
    require(economy.ore(0)==0 && economy.deliveryProgress(0)==0.5f, "No ore before the first delivery");
    sites[1].mine=false;
    sites[2].workshop=false;
    economy.update(11.0f,sites);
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
    economy.update(1.0f,sites);
    require(!economy.canRecruit(0,C::Worker) && economy.deliveryProgress(0)==0,
            "A lost house stops spending and collection");
    for (int base : {1,2}) {
        require(economy.ore(base)==0 && economy.deliveryProgress(base)==0.5f && economy.cart(base).position<0.5f,
                "An interrupted delivery restarts at the mine");
    }
    economy.update(11.0f,sites);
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
    route.update(1.99f,sites);
    require(route.cart(0).position>0.98f && route.cart(0).load==1 && route.ore(0)==0,
            "Ore remains on board until arrival");
    route.update(0.01f,sites);
    require(route.cart(0).position==1 && route.ore(0)==5, "Unload at the barracks");
    route.update(0.5f,sites);
    require(route.cart(0).position>0 && route.cart(0).position<1 && route.cart(0).load==0,
            "The cart returns empty");
    route.update(0.4f,sites);
    require(route.cart(0).position==0 && route.cart(0).load>0 && route.cart(0).load<1,
            "Load the next batch at the mine");
    route.update(0.6f,sites);
    require(std::abs(route.cart(0).position-0.5f)<0.001f && route.cart(0).load==1 && route.ore(0)==5,
            "A full cart follows the same track back");
    route.update(0.5f,sites);
    require(route.ore(0)==10 && route.cart(0).position==1, "Each arrival credits one load");
    sites[0].workshop=false;
    route.update(15,sites);
    require(route.ore(0)==10 && route.deliveryProgress(0)==0, "A broken route preserves stored ore");
    sites[0].workshop=true;

    Economy frames;
    for (int i=0;i<720;++i) frames.update(1.0f/60,sites);
    require(frames.ore(0)==30 && frames.ore(1)==30 && frames.ore(2)==30,
            "Small frame updates and batched updates yield the same ore");
}
