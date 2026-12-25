#include <array>
#include <cstdio>
#include <cstdlib>
#include "game/model/ally_attack.h"
#include "game/model/entities/player.h"

namespace {
using Battle = SkeletonEncounter;
using C = StrategyCampaign;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Combat levels: %s\n",message);
        std::exit(1);
    }
}
}

void levelCombatTests(SDL_Renderer* renderer) {
    TileModel arena({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(64,64);
    const auto at=[&](float x) { return SDL_FPoint{home.x+x,home.y}; };

    for (const auto& unit : VillageRoster::home) {
        Battle::Defender ally{home,2,4};
        ally.setLevel(2);
        ally.setLevel(2);
        check(ally.health==4 && ally.maxHealth==6,"Upgrading once preserves missing HP");
        Battle battle;
        battle.addFighter(at(30),C::Guard);
        AllyAttack attack;
        attack.engage(0,unit.kind,ally,0,battle,arena);
        attack.engage(Battle::attackDuration(unit.kind,0,false)*0.5f,unit.kind,ally,0,battle,arena);
        check(battle.health()==3,"Each companion gains damage at contact");
        ally.health=0;
        ally.setLevel(3);
        check(!ally.health && ally.maxHealth==8,"Training a vacant post cannot revive a companion");
    }

    for (bool spin : {false,true}) {
        Player hero(renderer,&arena);
        check(hero.setFootPosition(home),"Place the hero");
        Battle battle;
        battle.setPlayerLevel(3);
        battle.setPlayerLevel(4);
        check(battle.playerLevel()==3 && battle.playerHealthLimit()==9,"The hero stops at level three");
        battle.addBuilding(at(60),C::Hall,35);
        battle.addBuilding(at(-76),C::Workshop,30);
        battle.setFighterLevel(0,2);
        battle.requestStrike(spin);
        for (int i=0;i<80 && battle.health()==12;++i) {
            hero.update(0.05);
            battle.update(0.05,hero,arena);
        }
        check(battle.health()==(spin?8:9) && battle.fighters()[1].health==(spin?3:7),
              "Hero damage preserves the extra spin damage and reach");
    }

    Player hero(renderer,&arena);
    check(hero.setFootPosition(at(300)),"Keep the hero outside the encounter");
    Battle defense;
    for (float x : {0.0f,-240.0f}) {
        defense.addFriendlyTower(at(x));
        defense.addFighter(at(x+40),C::Guard);
    }
    defense.setFriendlyTowerLevel(1,3);
    check(defense.friendlyTowerLevel(0)==1 && defense.friendlyTowerLevel(1)==3,"Read individual tower levels");
    for (int i=0;i<6;++i) defense.update(0.1,hero,arena);
    check(defense.health()==4 && defense.fighters()[1].health==2,"Only the upgraded tower deals extra damage");

    Battle fortress;
    fortress.addFriendlyTower(home);
    fortress.setFriendlyTowerLevel(0,20);
    fortress.setFriendlyTowerLevel(0,21);
    fortress.addFighter(at(40),C::Guard);
    fortress.setFighterLevel(0,3);
    fortress.setFighterLevel(0,4);
    for (int i=0;i<6;++i) fortress.update(0.1,hero,arena);
    check(fortress.friendlyTowerLevel(0)==20 && fortress.fighters()[0].level==3 && fortress.health()==3,
          "The strongest tower hits for six and guards still stop at level three");

    const auto checkEnemy=[&](VillageRoster::Unit unit) {
        Battle battle;
        battle.addFighter(home,unit.kind,unit.look);
        const int base=battle.health();
        battle.strike(0,1,arena);
        battle.setFighterLevel(0,3);
        const auto& enemy=battle.fighters()[0];
        check(enemy.health==base+3 && enemy.maxHealth()==base+4,"Fighter upgrades preserve wounds and base HP");
        std::array allies{Battle::Defender{at(25),5,5}};
        for (int i=0;i<80 && allies[0].health==5;++i) battle.update(0.05,hero,arena,allies);
        check(allies[0].health==(enemy.isGolem()?1:2),"Enemy damage includes the heavy stomp bonus");
        battle.strike(0,enemy.health,arena);
        battle.revive(0);
        const bool boss=enemy.isGolem() || unit.kind==C::DarkMarshal;
        check(enemy.level==3 && enemy.health==(boss?0:base+4),"Only regular guards return at their saved level");
    };
    for (const auto& unit : VillageRoster::marshal) checkEnemy(unit);
    for (const auto& unit : VillageRoster::golem) checkEnemy(unit);

    Battle siege;
    check(hero.setFootPosition(home),"Enter tower range");
    siege.setPlayerSpawn(at(300));
    siege.setPlayerLevel(2);
    siege.addBuilding(at(80),C::Tower,25);
    siege.setFighterLevel(0,3);
    siege.addFighter(at(-230),C::Guard);
    siege.setFighterLevel(1,2);
    siege.strike(1,1,arena);
    for (int i=0;i<6;++i) siege.update(0.1,hero,arena);
    check(siege.remainingPlayerHealth()==4 && siege.health()==12,"Hostile towers gain HP and damage");
    siege.setPlayerLevel(3);
    check(siege.remainingPlayerHealth()==6,"Leveling a wounded hero preserves damage");
    for (int i=0;i<40;++i) siege.update(0.1,hero,arena);
    check(hero.getFootPosition().x==at(300).x && siege.remainingPlayerHealth()==9 &&
          siege.fighters()[1].health==7,"Respawning restores hero and enemy posts at their current level");
}
