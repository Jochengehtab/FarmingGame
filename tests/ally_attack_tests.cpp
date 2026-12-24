#include <cstdio>
#include <cstdlib>
#include "game/model/ally_attack.h"

namespace {
using C = StrategyCampaign;
using Defender = SkeletonEncounter::Defender;

void requireAllyAttack(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr,"%s\n",message); std::exit(1); }
}

void checkAttackCycle(C::Kind kind, TileModel& terrain, SDL_FPoint foot) {
    const bool flying=C::flying(kind);
    const float range=flying ? 76.0f : 34.0f;
    const float duration=C::attackDuration(kind);
    const float cooldown=flying ? 0.95f : 0.65f;
    SkeletonEncounter foes;
    foes.addFighter({foot.x+range,foot.y},C::Guard);
    foes.addFighter({foot.x+range+1,foot.y},C::Guard);
    Defender ally{foot,5,5};
    AllyAttack attack;
    requireAllyAttack(!attack.engage(0,kind,ally,1,foes,terrain) && !attack.victim,
                      "An ally must approach a fighter beyond its usual reach");
    const auto tick=[&](float dt) { return attack.engage(dt,kind,ally,0,foes,terrain); };
    for (int swing=0;swing<4;++swing) {
        const int before=foes.health();
        requireAllyAttack(tick(swing==0 ? 0.0f : 0.02f) && attack.victim==0 && attack.phase==0 &&
                          attack.variant()==swing%3 && foes.health()==before,
                          "All three drawings cycle without dealing damage on launch");
        tick(duration*0.24f);
        tick(duration*0.24f);
        requireAllyAttack(attack.phase<0.5f && foes.health()==before,"Wind-up leaves the victim unharmed");
        tick(duration*0.10f);
        requireAllyAttack(attack.phase==0.5f && foes.health()==before-1,
                          "Crossing the contact frame displays it and deals one damage");
        tick(duration*0.24f);
        tick(duration*0.24f);
        tick(cooldown-duration*1.06f-0.01f);
        requireAllyAttack(attack.phase==1 && !attack.victim && foes.health()==before-1,
                          "Recovery cannot hit twice or shorten the role's cooldown");
    }
}
} // namespace

void checkAllyAttacks() {
    TileModel terrain({},+[](int,int){return Biome::GRASS;});
    const auto foot=TileModel::tileToWorld(32,32);
    for (const auto& unit : VillageRoster::home) checkAttackCycle(unit.kind,terrain,foot);

    SkeletonEncounter foes;
    foes.addFighter({foot.x+33,foot.y},C::Guard);
    foes.addFighter({foot.x-33,foot.y},C::Guard);
    Defender ally{foot,5,5};
    AllyAttack blade;
    blade.engage(0,C::Blade,ally,0,foes,terrain);
    blade.engage(0.25f,C::Blade,ally,1,foes,terrain);
    requireAllyAttack(blade.victim==0 && blade.target.x>foot.x && foes.health()==4 &&
                      foes.fighters()[1].health==5,"A new order cannot redirect a swing in progress");

    AllyAttack shield;
    shield.engage(0,C::Shield,ally,0,foes,terrain);
    ally.position.x-=2;
    shield.engage(0.25f,C::Shield,ally,0,foes,terrain);
    requireAllyAttack(!shield.victim && foes.health()==4,"A target outside reach at contact is missed");
    ally.position=foot;
    AllyAttack spark;
    spark.engage(0,C::Spark,ally,0,foes,terrain);
    terrain.addStructureFootprint({foot.x+16,foot.y},6);
    spark.engage(0.25f,C::Spark,ally,0,foes,terrain);
    requireAllyAttack(!spark.victim && foes.health()==4,"A blocked strike cannot pass through a structure");

    TileModel water({},+[](int,int){return Biome::DEEP_WATER;});
    AllyAttack bee;
    requireAllyAttack(!bee.engage(0,C::Blade,ally,0,foes,water) && bee.engage(0,C::Bee,ally,0,foes,water),
                      "Only fliers can attack from water");
    foes.strike(0,4,water);
    bee.engage(0.2f,C::Bee,ally,1,foes,water);
    foes.revive(0);
    bee.engage(0.2f,C::Bee,ally,1,foes,water);
    requireAllyAttack(!bee.victim && foes.health()==5 && foes.fighters()[1].health==5,
                      "A fallen victim cannot transfer its pending hit to a replacement");

    SkeletonEncounter tower;
    const SDL_FPoint building{foot.x-56,foot.y};
    tower.addBuilding(building,C::Tower,24);
    terrain.addStructureFootprint(building,24);
    AllyAttack worker;
    worker.engage(0,C::Worker,ally,0,tower,terrain);
    worker.engage(0.25f,C::Worker,ally,0,tower,terrain);
    requireAllyAttack(tower.health()==tower.fighters()[0].maxHealth()-1,
                      "Melee attacks use the building edge for range and contact");
}
