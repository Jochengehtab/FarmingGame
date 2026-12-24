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
    require(economy.ore(0)==30 && economy.ore(1)==0 && economy.ore(2)==30,
            "Each operating mine delivers only to its own house");
    require(!economy.recruit(1,C::Worker) && !economy.recruit(2,C::Guard),
            "A purchase needs local funds and a working barracks");
    require(economy.recruit(0,C::Worker) && economy.ore(0)==15 && !economy.recruit(0,C::Blade),
            "Worker price and insufficient funds are enforced");
    require(economy.ore(0)==15 && economy.ore(2)==30, "Failed purchases leave balances intact");

    sites[0].hall=false;
    sites[1].mine=true;
    sites[2].workshop=true;
    sites[2].mine=false;
    economy.update(1.0f,sites);
    require(!economy.canRecruit(0,C::Worker) && economy.deliveryProgress(0)==0,
            "A lost house stops spending and collection");
    require(economy.ore(1)==0 && economy.deliveryProgress(1)==0.5f, "An interrupted delivery is cancelled");
    require(economy.recruit(2,C::Archer) && economy.ore(2)==0, "A village may spend stored ore after losing its mine");
    economy.update(11.0f,sites);
    require(economy.ore(0)==15 && economy.ore(2)==0 && economy.recruit(1,C::Guard),
            "Only the second village receives income");

    sites.fill({true,true,true});
    economy.update(24.0f,sites);
    for (auto kind : {C::Hall,C::Workshop,C::Mine,C::Tower,C::Depot,C::DarkMarshal})
        require(!economy.recruit(0,kind), "Buildings and the marshal cannot be bought as troops");
    require(economy.ore(0)==75 && !economy.recruit(-1,C::Blade) && !economy.recruit(3,C::Worker),
            "Reject invalid purchases without charging a village");
    for (auto kind : {C::Blade,C::Shield,C::Spark,C::Guard,C::Archer,C::Scout,C::Bee,C::Dragonfly})
        require(Economy::price(kind)==30 && economy.canRecruit(1,kind), "Ordinary troops share the campaign price");

    Economy frames;
    for (int i=0;i<720;++i) frames.update(1.0f/60,sites);
    require(frames.ore(0)==30 && frames.ore(1)==30 && frames.ore(2)==30,
            "Small frame updates and batched updates yield the same ore");
}
