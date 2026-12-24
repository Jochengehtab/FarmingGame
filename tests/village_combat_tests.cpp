#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "game/model/entities/player.h"
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/tile_model.h"

namespace {
using C = StrategyCampaign;
using Battle = SkeletonEncounter;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Village combat: %s\n",message);
        std::exit(1);
    }
}

void checkTowers(SDL_Renderer* renderer, TileModel& arena, Player& hero, SDL_FPoint home) {
    Battle attack;
    check(hero.setFootPosition({home.x+230,home.y}),"Move the hero outside tower range");
    attack.addBuilding(home,C::Tower,25,1);
    attack.addBuilding({home.x-90,home.y},C::Tower,25,2);
    attack.addFighter({home.x-45,home.y},C::Shield,TroopLook::Riffwart,2);
    std::array allies{Battle::Defender{{home.x+140,home.y},4,4}};
    for (int i=0;i<20;++i) attack.update(0.05,hero,arena,allies);
    check(allies[0].health==4 && attack.fighters()[2].health==5,"No long-range or inter-village damage");

    allies[0].position.x = home.x+100;
    attack.update(0.05,hero,arena,allies);
    attack.update(0.15,hero,arena,allies);
    check(attack.fighters()[0].shotTime>0 && attack.fighters()[1].shotTime==0 && allies[0].health==4,
          "Only the nearby tower shoots, with damage delayed until impact");
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    attack.renderTowerShots(renderer,arena,1,80-home.x,160-home.y);
    const SDL_Rect sample{80,0,100,170};
    SDL_Surface* image=SDL_RenderReadPixels(renderer,&sample);
    check(image!=nullptr,"Capture the tower projectile");
    int visible=0;
    for (int y=0;y<image->h;++y) for (int x=0;x<image->w;++x) {
        Uint8 r,g,b,a;
        if (SDL_ReadSurfacePixel(image,x,y,&r,&g,&b,&a) && r==255 && g==126 && b==69) ++visible;
    }
    SDL_DestroySurface(image);
    check(visible>0,"A tower projectile is visible between launch and impact");
    attack.update(0.2,hero,arena,allies);
    check(allies[0].health==3,"A tower deals one hit on impact");
    for (int i=0;i<10 && attack.fighters()[0].shotTime==0;++i) attack.update(0.1,hero,arena,allies);
    check(attack.fighters()[0].shotTime>0,"A surviving tower reloads");
    allies[0].position.x = home.x+140;
    for (int i=0;i<4;++i) attack.update(0.1,hero,arena,allies);
    check(allies[0].health==3,"A target leaving tower range before impact evades the hit");
    allies[0].position.x = home.x+100;
    attack.strike(0,8,arena);
    attack.revive(0);
    for (int i=0;i<20;++i) attack.update(0.1,hero,arena,allies);
    check(!attack.health() && allies[0].health==3,"Destroyed towers stop attacking and cannot be recruited");

    Battle defense;
    defense.addFriendlyTower(home);
    defense.addFighter({home.x+60,home.y},C::Guard,TroopLook::Strohwick,1);
    for (int i=0;i<6;++i) defense.update(0.1,hero,arena);
    check(defense.health()==4,"Home tower defends against intruders");
    defense.strike(0,4,arena);
    defense.revive(0);
    const auto& guard = defense.fighters()[0];
    check(guard.health==5 && guard.base==1 && guard.look==TroopLook::Strohwick && guard.position.x==home.x+60,
          "An enemy recruit retains its base, post and drawing");
}

void checkStomp(TileModel& arena, Player& hero, SDL_FPoint home) {
    for (bool dodge : {false,true}) {
        Battle battle;
        battle.addFighter(home,C::Guard,TroopLook::Brummfels,2);
        check(hero.setFootPosition({home.x+25,home.y}),"Place the hero within stomp range");
        std::array allies{Battle::Defender{{home.x+28,home.y},4,4}};
        battle.update(0.05,hero,arena,allies);
        const auto& boss=battle.fighters()[0];
        check(boss.attackVariant==0 && boss.windup>0 && boss.health>Battle::enemyMaxHealth,"Boss prepares a stomp");
        for (int i=0;i<16;++i) battle.update(0.05,hero,arena,allies);
        check(battle.remainingPlayerHealth()==5 && boss.windup>0,"No damage before sole contact");
        if (dodge) check(hero.setFootPosition({home.x+75,home.y}),"Sidestep the stomp");
        battle.update(0.05,hero,arena,allies);
        const int expected=dodge?5:3;
        check(battle.remainingPlayerHealth()==expected && boss.strikeAnimation>0,"Recheck range at sole contact");
        for (int i=0;i<30;++i) battle.update(0.05,hero,arena,allies);
        check(battle.remainingPlayerHealth()==expected && allies[0].health==4 && boss.shotTime==0 && boss.position.x==home.x,
              "Brummfels completes recovery without retargeting, chasing or dealing follow-up damage");
    }
    Battle heavy;
    heavy.addFighter(home,C::Guard,TroopLook::Brummfels,2);
    check(hero.setFootPosition({home.x+90,home.y}),"Place hero beyond stomp range");
    for (int i=0;i<10;++i) heavy.update(0.1,hero,arena);
    check(std::abs(heavy.getPosition().x-home.x-16)<0.01f,"Heavy gait covers exactly one stride per second");
}
}

void checkVillageCombat(SDL_Renderer* renderer) {
    TileModel arena(Selection{},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(20,20);
    Player hero(renderer,&arena);
    checkTowers(renderer,arena,hero,home);
    checkStomp(arena,hero,home);

    TileModel channel(Selection{},+[](int x,int){return x==20 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    Player across(renderer,&channel);
    check(across.setFootPosition(TileModel::tileToWorld(21,20)),"Start across a river");
    Battle sky;
    const auto bank=TileModel::tileToWorld(19,20);
    sky.addFighter(bank,C::Bee,TroopLook::Kurbio,1);
    for (int i=0;i<12;++i) sky.update(0.05,across,channel);
    check(sky.remainingPlayerHealth()==4 && sky.getPosition().x==bank.x,"Flying enemies can attack across water");

    Battle siege;
    const auto distant=TileModel::tileToWorld(34,20);
    arena.addStructureFootprint(distant,35);
    arena.addStructureFootprint(TileModel::tileToWorld(22,20),35);
    siege.addBuilding(distant,C::Hall,35,2);
    const auto step=siege.approach(0,home,arena,true);
    check((step.x!=home.x || step.y!=home.y) && arena.canOccupy(step),
          "A blocked approach continues towards a hall beyond the local pathfinding window");
}
