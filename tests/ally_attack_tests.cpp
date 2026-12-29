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
        const float duration=SkeletonEncounter::attackDuration(kind,swing%3,false);
        requireAllyAttack(duration>=1.0f && (!flying || duration>=1.4f),"Village attacks have time for a full swing");
        requireAllyAttack(tick(swing==0 ? 0.0f : 0.02f) && attack.victim==0 && attack.phase==0 &&
                          attack.variant()==swing%3 && foes.health()==before,
                          "All three drawings cycle without dealing damage on launch");
        tick(duration*0.24f);
        tick(duration*0.24f);
        requireAllyAttack(attack.phase<0.5f && foes.health()==before,"Wind-up leaves the victim unharmed");
        tick(duration*0.10f);
        requireAllyAttack(attack.phase==0.5f && foes.health()==before-1,
                          "Crossing the contact frame displays it and deals one damage");
        tick(duration*0.40f);
        requireAllyAttack(attack.phase>0.95f && attack.phase<1 && attack.victim==0,
                          "The attack remains visible through the last part of recovery");
        tick(duration*0.03f);
        tick(AllyAttack::rest(kind)-0.01f);
        requireAllyAttack(attack.phase==1 && !attack.victim && attack.cooldown>0 && foes.health()==before-1,
                          "Recovery cannot hit twice or shorten the role's cooldown");
    }
}
} // namespace

void checkAllyAttacks() {
    TileModel terrain({},+[](int,int){return Biome::GRASS;});
    const auto foot=TileModel::tileToWorld(32,32);
    for (const auto& unit : VillageRoster::home) checkAttackCycle(unit.kind,terrain,foot);

    SkeletonEncounter crowd;
    crowd.addBuilding({foot.x+4,foot.y},C::Tower,25,2);
    crowd.addFighter({foot.x+8,foot.y},C::Guard,TroopLook::Standard,1);
    crowd.addFighter({foot.x+32,foot.y},C::Guard,TroopLook::Standard,2);
    crowd.addFighter({foot.x-23,foot.y},C::Guard,TroopLook::Standard,2);
    crowd.setTruces(1);
    requireAllyAttack(crowd.nearbyOpponent(foot,terrain)==3,"Choose the nearest hostile fighter, not a building or ally");
    terrain.addStructureFootprint({foot.x-12,foot.y},4);
    requireAllyAttack(crowd.nearbyOpponent(foot,terrain)==2,"Do not chain attacks through a wall");
    terrain.removeStructureFootprint({foot.x-12,foot.y});

    SkeletonEncounter foes;
    foes.addFighter({foot.x+33,foot.y},C::Guard);
    foes.addFighter({foot.x-33,foot.y},C::Guard);
    Defender ally{foot,5,5};
    AllyAttack blade;
    blade.engage(0,C::Blade,ally,0,foes,terrain);
    blade.engage(SkeletonEncounter::attackDuration(C::Blade,0,false)*0.5f,C::Blade,ally,1,foes,terrain);
    requireAllyAttack(blade.victim==0 && blade.target.x>foot.x && foes.health()==4 &&
                      foes.fighters()[1].health==5,"A new order cannot redirect a swing in progress");

    AllyAttack shield;
    shield.engage(0,C::Shield,ally,0,foes,terrain);
    ally.position.x-=2;
    shield.engage(SkeletonEncounter::attackDuration(C::Shield,0,false)*0.5f,C::Shield,ally,0,foes,terrain);
    requireAllyAttack(!shield.victim && foes.health()==4,"A target outside reach at contact is missed");
    ally.position=foot;
    AllyAttack spark;
    spark.engage(0,C::Spark,ally,0,foes,terrain);
    terrain.addStructureFootprint({foot.x+16,foot.y},6);
    spark.engage(SkeletonEncounter::attackDuration(C::Spark,0,false)*0.5f,C::Spark,ally,0,foes,terrain);
    requireAllyAttack(!spark.victim && foes.health()==4,"A blocked strike cannot pass through a structure");

    TileModel water({},+[](int,int){return Biome::DEEP_WATER;});
    AllyAttack bee;
    requireAllyAttack(!bee.engage(0,C::Blade,ally,0,foes,water) && bee.engage(0,C::Bee,ally,0,foes,water),
                      "Only fliers can attack from water");
    TileModel shore({},+[](int x,int){return x==31 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    SkeletonEncounter guard;
    guard.addFighter(foot,C::Guard);
    const auto wetFlank=TileModel::tileToWorld(31.25f,32);
    requireAllyAttack(shore.isWaterAt(wetFlank) && !guard.canStrike(0,wetFlank,shore) &&
                      guard.canStrike(0,wetFlank,shore,AllyAttack::reach(C::Bee),true),
                      "A melee flank must be dry even if the ray immediately leaves the water");
    foes.strike(0,4,water);
    bee.engage(0.2f,C::Bee,ally,1,foes,water);
    requireAllyAttack(!bee.victim && bee.targetSlot==0 && bee.target.x==foot.x+33,
                      "The bee completes its dash toward the original point if its target falls");
    foes.revive(0);
    bee.engage(SkeletonEncounter::attackDuration(C::Bee,0,false)*0.5f,C::Bee,ally,1,foes,water);
    requireAllyAttack(!bee.victim && foes.health()==5 && foes.fighters()[1].health==5,
                      "A fallen victim cannot transfer its pending hit to a replacement");

    SkeletonEncounter tower;
    const SDL_FPoint building{foot.x-56,foot.y};
    tower.addBuilding(building,C::Tower,24);
    terrain.addStructureFootprint(building,24);
    AllyAttack worker;
    worker.engage(0,C::Worker,ally,0,tower,terrain);
    worker.engage(SkeletonEncounter::attackDuration(C::Worker,0,false)*0.5f,C::Worker,ally,0,tower,terrain);
    requireAllyAttack(tower.health()==tower.fighters()[0].maxHealth()-1,
                      "Melee attacks use the building edge for range and contact");
    const auto clickY=building.y-terrain.getElevationAtWorld(building.x,building.y)-22;
    tower.addFighter(building,C::Guard);
    requireAllyAttack(tower.targetAt(building.x,clickY,terrain)==1,
                      "A normal attack picks the fighter in front of a building");
    requireAllyAttack(tower.targetAt(building.x,clickY,terrain,nullptr,true)==0,
                      "An explicit order reaches a tower through an overlapping guard");
    requireAllyAttack(!tower.canStrike(0,{foot.x+40,foot.y},terrain,AllyAttack::reach(C::Bee),true),
                      "A second building still obstructs an aerial strike");
    terrain.removeStructureFootprint({foot.x+16,foot.y});
    for (auto kind:{C::Bee,C::Dragonfly}) {
        AllyAttack flier;
        Defender pilot{{foot.x+40,foot.y},3,3};
        const int before=tower.health();
        requireAllyAttack(flier.engage(0,kind,pilot,0,tower,terrain),"Fliers target the tower edge");
        flier.engage(SkeletonEncounter::attackDuration(kind,0,false)*.5f,kind,pilot,0,tower,terrain);
        requireAllyAttack(tower.health()==before-1,"Aerial hits damage the selected tower");
    }
    tower.strike(0,100,terrain);
    requireAllyAttack(!tower.canStrike(0,foot,terrain) &&
                      tower.targetAt(building.x,clickY,terrain,nullptr,true)==1 && terrain.canOccupy(building),
                      "A fallen tower releases its footprint and cannot intercept further orders");
}
