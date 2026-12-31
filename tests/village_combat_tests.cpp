#include <SDL3/SDL.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <set>
#include "game/model/entities/player.h"
#include "game/model/entities/skeleton_encounter.h"
#include "game/model/tile_model.h"
#include "game/model/village_builders.h"
#include "game/model/infirmary.h"
#include "game/view/strategy_atlas.h"
#include "game/view/wall_connections.h"
#include "game/view/raid_alert.h"
#include "game/view/tile_renderer.h"

namespace {
using C = StrategyCampaign;
using Battle = SkeletonEncounter;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Village combat: %s\n",message);
        std::exit(1);
    }
}

void checkInfirmary() {
    Infirmary::Treatment patient;
    int hp=2;
    const auto wait=[&](int seconds,bool raid=false,float distance=180,int level=1) {
        for (int i=0;i<seconds*4;++i)
            patient.update(.25f,{100,100},level,raid,{100+distance,100},hp,5,0);
    };
    wait(11);
    check(hp==2,"A fresh patient must stay in range for twelve seconds");
    wait(1);
    check(hp==3 && patient.pulse>0,"A full interval heals one point at the edge");
    wait(23,true);
    check(hp==3,"Raids halve healing speed");
    wait(1,true);
    check(hp==4,"A raid still permits a slow recovery");
    wait(11);
    wait(1,false,181);
    wait(1);
    check(hp==4,"Leaving the radius resets recovery");
    for (int i=0;i<12;++i) {
        patient.update(.25f,{100,100},1,true,{100,100},hp,5,.4f);
        wait(10,true);
    }
    check(hp==4,"Sustained enemy hits prevent healing");
    wait(60,false,250);
    check(hp==4,"The initial radius does not cover the whole map");
    wait(60,false,250,20);
    check(hp==5,"Upgrades widen the radius and never over-heal");
    hp=0;
    wait(60);
    check(!hp,"The hut never revives fallen troops");
}

void checkFollowUp(SDL_Renderer* renderer) {
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto p=TileModel::tileToWorld(30,30);
    Player hero(renderer,&land);
    check(hero.setFootPosition(p),"Place hero for consecutive attacks");
    Battle fight;
    fight.setPlayerLevel(3);
    fight.addFighter({p.x+30,p.y},C::Guard);
    fight.addFighter({p.x-21,p.y},C::Guard);
    fight.strike(0,4,land);
    fight.setTarget(0);
    const auto tick=[&] {
        fight.assist(hero,&land);
        hero.update(.04);
        fight.update(.04,hero,land);
    };
    for (int i=0;i<60 && fight.health();++i) tick();
    check(!fight.health() && fight.fighters()[1].health==Battle::enemyMaxHealth && fight.hasTarget(),
          "Finish the ordered target first without transferring the same hit");
    for (int i=0;i<75 && fight.fighters()[1].health==Battle::enemyMaxHealth;++i) tick();
    check(fight.fighters()[1].health<Battle::enemyMaxHealth,"Strike the nearby guard on the next swing");

    Battle squad;
    squad.addFighter({p.x-15,p.y},C::Guard);
    squad.addFighter({p.x+Battle::strikeRange,p.y},C::Guard);
    squad.addFighter({p.x+Battle::strikeRange+1,p.y},C::Guard);
    squad.update(0,hero,land);
    check(!squad.hasTarget(),"Standing next to a guard alone is not an attack order");
    squad.setTarget(0);
    squad.strike(0,100,land);
    squad.update(0,hero,land);
    check(squad.hasTarget(),"A teammate's finishing blow also allows a follow-up at melee range");
    squad.strike(1,100,land);
    squad.update(0,hero,land);
    check(!squad.hasTarget() && !squad.nearbyOpponent(p,land,true),
          "One step outside melee range is too far, even for fliers");
    squad.revive(0);
    squad.revive(1);
    squad.setTarget(0);
    squad.strike(0,100,land);
    squad.cancelTarget();
    squad.update(0,hero,land);
    check(!squad.hasTarget(),"A move order cancels a pending follow-up");
}

void checkWallConnections(SDL_Renderer* renderer) {
    const auto center=TileModel::tileToWorld(20,20);
    const SDL_FPoint adjacent[]{TileModel::tileToWorld(19,20),TileModel::tileToWorld(20,19),
                                TileModel::tileToWorld(20,21),TileModel::tileToWorld(21,20)};
    StrategySprites::Atlas atlas(renderer,C::Wall);
    C::Entity wall;
    wall.kind=C::Wall;
    for (int mask=0;mask<16;++mask) {
        WallConnections links;
        links.add(center,0);
        for (int i=0;i<4;++i) if (mask & (1<<i)) links.add(adjacent[i],0);
        check(links.mask(center)==mask,"A wall opens only the occupied edges of its tile");
        for (int i=0;i<4;++i)
            check(links.mask(adjacent[i])==((mask & (1<<i)) ? (8>>i) : 0),"Wall connections are reciprocal");
        for (int level=0;level<=20;++level) {
            StrategySprites::UnitMotion m;
            m.level=level;
            m.wallLinks=mask;
            const bool connected=mask && level;
            const int index=level ? level-1 : 20;
            int seen=0;
            SpriteSequence::ReflectionPass pass(renderer,[&](float,SDL_Texture* texture,SDL_FRect src,
                                                              SDL_FRect dst,SDL_FlipMode) {
                ++seen;
                check(src.x==64*(connected ? mask-1 : index%7) && src.y==84*(connected ? level-1 : index/7) &&
                      src.x+64<=texture->w && src.y+84<=texture->h,"Wall, reflection and rubble use the correct cell");
                check(dst.x==0 && dst.y==0 && dst.w==64 && dst.h==84,"Joining keeps the wall footprint");
            });
            atlas.draw(renderer,wall,{32,64},2,{255,255,255,255},m);
            check(seen==1,"Each wall submits a single complete sprite");
        }
    }
    WallConnections ends;
    ends.add(adjacent[0],0);
    ends.add(adjacent[3],0);
    ends.add(TileModel::tileToWorld(19,19),16);
    check(!ends.mask(adjacent[0]) && !ends.mask(adjacent[3]),"Open ends stay capped across a breach or cliff");
    ends.add(center,0);
    check(ends.mask(center)==9 && ends.mask(adjacent[0])==8 && ends.mask(adjacent[3])==1,
          "Placing or repairing the missing section reconnects both ends");
}

void checkRaids(SDL_Renderer* renderer) {
    using End=Battle::Ending;
    const auto home=TileModel::tileToWorld(90,90);
    const SDL_FPoint wall{home.x+96,home.y};
    const SDL_FPoint post{home.x+164,home.y};
    TileModel land({},+[](int,int){return Biome::GRASS;});
    Player hero(renderer,&land);
    check(hero.setFootPosition({home.x-230,home.y}),"Move the hero clear of the siege");
    land.addStructureFootprint(home,35);
    land.addStructureFootprint(wall,18);
    // A treaty with the two story leaders leaves the other two armies active.
    Battle fronts;
    fronts.defend(home);
    check(!RaidAlert::current(fronts).visible(),"No raid alert without a hostile army");
    for (int base : VillageRoster::rivals) {
        const SDL_FPoint camp{home.x+1000*base,home.y};
        fronts.addBuilding(camp,C::Hall,35,base);
        for (auto unit:*VillageRoster::companies[base-1]) fronts.addFighter(camp,unit.kind,unit.look,base);
    }
    for (int base : VillageRoster::rivals) {
        fronts.setTruces(base-1);
        check(fronts.approaching()==base,"The next hostile village is eligible for a raid");
        for (int i=0;i<600 && !fronts.raiders();++i) fronts.update(.25,hero,land);
        check(fronts.raiders()==3,"Launch three attackers and retain a home garrison");
        check((fronts.takeSounds() & cue(Sound::Raid)) && !fronts.takeSounds(),"Signal a raid once per wave");
        const auto alert=RaidAlert::current(fronts);
        check(alert.base==base && alert.attackers==3 && !alert.seconds,"One active alert identifies the attacking faction");
        const auto focus=alert.target(fronts);
        check(focus && fronts.fighters()[*focus].raiding && fronts.fighters()[*focus].base==base,
              "Jump to a live attacker from the announced faction");
        for (const auto& foe:fronts.fighters()) if (foe.raiding)
            check(foe.base==base && !foe.isBuilding(),"Only the active army marches");
    }
    Battle raid;
    raid.defend(home);
    raid.addWall(wall);
    raid.addFighter(post,C::Guard);
    raid.addBuilding({home.x+320,home.y},C::Hall,35,1);
    raid.addFighter({home.x+350,home.y},C::DarkMarshal);
    for (int i=0;i<259;++i) raid.update(.25,hero,land);
    check(!RaidAlert::current(raid).visible(),"No early countdown");
    raid.update(.25,hero,land);
    const auto incoming=RaidAlert::current(raid);
    check(incoming.seconds==25 && incoming.base==1 && !incoming.attackers,"Warn 25 seconds before departure");
    check(incoming.target(raid)==0,"The countdown points to the departing guard, not the hall or the leader");
    auto split=raid;
    split.addFighter({home.x+860,home.y},C::Guard);
    for (int i=0;i<100;++i) split.update(.25,hero,land);
    const auto scattered=RaidAlert::current(split);
    check(scattered.attackers==2 && scattered.target(split)==0 && scattered.target(split,0)==3 &&
          scattered.target(split,3)==0,"Cycle between separated attackers without jumping to empty terrain");
    split.strike(0,100,land);
    check(RaidAlert::current(split).target(split,0)==3,"A fallen attacker cannot retain the camera");
    VillagePanel panel;
    for (auto size:std::array<SDL_Point,5>{{{360,640},{640,360},{960,540},{1280,720},{1920,1080}}}) {
        const auto ui=VillagePanel::layout(size.x,size.y);
        const auto clear=[&](SDL_FRect control) {
            const auto bar=ui.dock(), box=RaidAlert::bounds(size.x,size.y,&panel);
            check(box.x==10 && box.y+box.h<=size.y-45 && box.x+box.w<=size.x &&
                  !SDL_HasRectIntersectionFloat(&box,&bar) && !SDL_HasRectIntersectionFloat(&box,&control),
                  "The upper left warning clears village controls and the hall status");
        };
        clear(ui.dock());
        panel.menuOpen=true;
        for (int i=0;i<9;++i) clear(ui.entry(i));
        panel.close();
        panel.building=true;
        for (int i=0;i<int(VillagePanel::choices.size());++i) clear(ui.option(i));
        panel.close();
        panel.trading=true;
        clear(ui.ledger(0,225));
        panel.close();
        panel.boarding=true;
        clear(ui.message());
        clear(ui.flightMap());
        panel.close();
        panel.placement=C::Wall;
        clear(ui.message());
        panel.close();
    }
    auto* art=FigureAnimations::load(renderer,"assets/village_raid_alert.png");
    check(art && art->w==148 && art->h==34,"The red warning panel ships with the game");
    incoming.draw(renderer,art,RaidAlert::bounds(1104,855,&panel));
    SDL_DestroyTexture(art);
    for (int i=260;i<359;++i) raid.update(.25,hero,land);
    check(RaidAlert::current(raid).seconds==1,"Round the final warning second up");
    check(!raid.raiders() && raid.approaching()==1,"The player gets a warning before departure");
    raid.update(.25,hero,land);
    check(raid.raiders()==1 && !raid.fighters()[2].raiding,"The first patrol leaves the Marshal at home");
    const auto patient=hero.getFootPosition();
    std::array<Battle::Defender,4> wounded{{{patient,1,4},{patient,2,3},{patient,0,3},
                                           {{patient.x,patient.y+181},1,2}}};
    for (int i=0;i<95;++i) raid.treatWounded(.25f,patient,1,patient,wounded);
    check(wounded[0].health==1 && wounded[1].health==2,"An active raid doubles the treatment interval");
    raid.treatWounded(.25f,patient,1,patient,wounded);
    check(wounded[0].health==2 && wounded[1].health==3 && wounded[0].treatment.pulse>0 &&
          !wounded[2].health && wounded[3].health==1,
          "All nearby living guards recover independently, including the last point");
    auto peace=raid;
    peace.addBuilding({home.x+430,home.y},C::Hall,35,2);
    peace.addFighter({home.x+450,home.y},C::Guard,TroopLook::Brummfels,2);
    peace.addBuilding(hero.getFootPosition(),C::Tower,25,1);
    peace.addFriendlyTower(post);
    peace.setTarget(0);
    peace.setTruces(1);
    check(!RaidAlert::current(peace).visible(),"Call off the warning when the attacking faction becomes allied");
    check(!RaidAlert::current(peace).target(peace,0),"A dismissed warning has no camera target");
    check(!peace.hasTarget() && !peace.raiders() && peace.approaching()==2,
          "The Marshal withdraws his patrol but Brummfels is still hostile");
    peace.strike(0,100,land);
    peace.setTruces(2);
    for (int i=0;i<650;++i) peace.update(.25,hero,land);
    check(!peace.approaching() && !peace.raiders() && peace.health()==Battle::enemyMaxHealth &&
          peace.remainingPlayerHealth()==Battle::playerMaxHealth && !peace.threatened(hero.getFootPosition()),
          "A truce stops attacks and tower fire in both directions");
    peace.setTruces(0);
    check(peace.approaching()==2,"Replaying restores the next opponent");
    for (int i=0;i<150 && raid.wall(0).health;++i) {
        raid.update(.25,hero,land);
        check(raid.hall().health==10,"A blocking segment takes hits before the hall");
    }
    check(!raid.wall(0).health && land.canOccupy(wall),"Breaking a wall opens its collision footprint");
    check(raid.wall(0).collapseLeft==Battle::collapseDuration,"A breach starts the wall collapse at impact");
    std::ostringstream state;
    raid.writeBattle(state,hero,{});
    auto restored=raid;
    std::istringstream malformed("DEFENCE1 3 2 0 12");
    check(!restored.readBattle(malformed,hero,land,{}) && restored.hall().health==10,
          "Reject corrupt raids without partial state changes");
    std::istringstream saved(state.str());
    check(restored.readBattle(saved,hero,land,{}) && restored.raiders()==1 && !restored.wall(0).health,
          "The attack and breach survive a round trip");
    for (int i=0;i<150 && raid.ending()==End::None;++i) raid.update(.25,hero,land);
    check(raid.ending()==End::Escape,"A standing hero escapes a fallen hall");
    check(!RaidAlert::current(raid).visible(),"No alert over the ending");
    check(raid.hall().collapseLeft>0 && !restored.wall(0).collapseLeft,
          "The last hit drops the hall, but loading an old breach never replays it");
    check(!raid.repair(C::Hall,0,land,hero.getFootPosition(),{}),"A lost village cannot be repaired");
    auto breach=restored;
    check(!breach.repair(C::Wall,0,land,hero.getFootPosition(),{}),"Do not entomb a raider in the breach");
    breach.strike(0,100,land);
    check(!RaidAlert::current(breach).visible(),"The last raider falling dismisses the notice");
    check(breach.repair(C::Wall,0,land,hero.getFootPosition(),{}) && breach.wall(0).health==1 && !land.canOccupy(wall),
          "A safe breach can be rebuilt with one hammer hit");
    land.removeStructureFootprint(wall);
    restored.strike(0,100,land);
    restored.strike(1,100,land);
    for (int i=0;i<400;++i) restored.update(.25,hero,land);
    check(!restored.raiders() && !restored.approaching() && land.canOccupy(wall) && !restored.wall(0).health,
          "After the last wave a safe breach stays open until a builder repairs it");
    const SDL_FPoint corner{home.x+134.4f,home.y+38.4f};
    land.addStructureFootprint({home.x+96,home.y+48},30);
    check(land.crossesStructure(corner,{home.x+36,home.y+13}),
          "Even a subpixel clip of a workshop corner blocks a long path");
    Battle flank;
    flank.defend(home);
    flank.addBuilding({home.x+320,home.y},C::Hall,35,1);
    flank.addFighter(corner,C::Guard);
    for (int i=0;i<560 && flank.ending()==End::None;++i) flank.update(.25,hero,land);
    check(flank.ending()==End::Escape,"A lone guard rounds the workshop to reach the hall");
    Battle pair;
    pair.defend(home);
    std::ostringstream rush;
    rush<<"DEFENCE2 1 50 2 0 0 25 "<<home.x-230<<' '<<home.y<<"\n0\n";
    for (float dx:{-58.f,58.f}) {
        pair.addFighter({home.x+dx,home.y},C::Guard);
        rush<<"5 "<<home.x+dx<<' '<<home.y<<" 1\n";
    }
    std::istringstream simultaneous(rush.str());
    check(pair.readBattle(simultaneous,hero,land,{}),"Load two raiders at the hall");
    pair.update(.01,hero,land);
    check(pair.lethalHallHitIn(5)>0,"Two simultaneous blows can be lethal together");
    pair.strike(0,100,land);
    check(!pair.lethalHallHitIn(5),"One surviving guard cannot take the last two hit points");

    for (int base : {1,2}) {
        Battle attack;
        attack.defend(home);
        const SDL_FPoint foe{home.x+58,home.y};
        attack.addFighter(foe,C::Guard,base==2?TroopLook::Brummfels:TroopLook::Standard,base);
        std::ostringstream record;
        record<<"DEFENCE2 1 50 1 0 0 25 "<<home.x-230<<' '<<home.y<<"\n0\n5 "<<foe.x<<' '<<foe.y<<" 1\n";
        std::istringstream snapshot(record.str());
        check(attack.readBattle(snapshot,hero,land,{}),"Load a fallen hero during a siege");
        for (int i=0;i<40 && !attack.lethalHallHitIn(.46f);++i) attack.update(.1,hero,land);
        check(attack.lethalHallHitIn(.46f)>0 && attack.hall().health==1 && attack.ending()==End::None,
              "Identify the committed lethal blow before damage, including the golem stomp");
        auto savedHall=attack;
        savedHall.strike(0,100,land);
        check(!savedHall.lethalHallHitIn(.46f),"Defeating the attacker cancels the camera cue");
        if (base==1) {
            savedHall=attack;
            check(savedHall.repair(C::Hall,0,land,hero.getFootPosition(),{}) && !savedHall.lethalHallHitIn(.46f),
                  "Repairing above lethal damage cancels the camera cue");
        }
        for (int i=0;i<40;++i) attack.update(.25,hero,land);
        check(attack.ending()==(base==2?End::Awakening:End::Pardon) && !attack.remainingPlayerHealth(),
              "The winning force determines the fallen hero's ending");
    }
}

void checkRaidCrossings(SDL_Renderer* renderer) {
    // Both endpoints are beside the same bank. The dry road is longer in
    // travel time, but the ship should only follow the bank at the docks.
    TileModel river({},+[](int,int y){
        return y==10 || (y>=30 && y<33) || (y>=60 && y<69) ? Biome::SHALLOW_WATER : Biome::GRASS;
    });
    for (const auto [bank,width]:{Point{10,1},Point{30,3},Point{60,9}}) {
        const auto tile=TileModel::tileToWorld;
        WaterRoute::Berth pier{tile(10,bank-1),tile(10,bank),{}};
        TroopRoute planner;
        WaterRoute trip;
        for (int tick=0;tick<256;++tick) {
            int budget=32;
            if (planner.planRaid(river,pier.shore,tile(72,bank-1),budget,pier,trip)) break;
        }
        check(trip.channel.size()>=60 && !trip.landing.empty(),"Board and disembark even in a narrow channel");
        const int clearance=std::min(2,width/2);
        for (auto p:trip.channel) {
            const auto t=TileModel::worldToTile(p.x,p.y);
            check(river.isWaterAt(p),"Stay on water while seeking a wider channel");
            if (t.x>=20 && t.x<=60)
                check(t.y>=bank+clearance && t.y<bank+width-clearance,
                      "Prefer open water over the shortest shoreline track");
        }
    }
    TileModel land({},+[](int x,int y){
        if (x==24 && y<39) return Biome::ROCK;
        if (x>=20 && x<=28) return Biome::DEEP_WATER;
        return Biome::GRASS;
    });
    const auto at=[](int x){return TileModel::tileToWorld(x,32);};
    Player hero(renderer,&land);
    check(hero.setFootPosition(at(72)),"Leave the landing clear");
    const auto hall=at(57);
    land.addStructureFootprint(hall,35);
    const auto attack=[&](C::Kind kind,int base,bool harbour) {
        Battle raid;
        raid.defend(hall);
        raid.addBuilding(at(6),C::Hall,35,base);
        raid.addFighter(at(10),kind,TroopLook::Standard,base);
        if (harbour) raid.addFighter(at(11),C::Blade,TroopLook::Standard,base);
        if (harbour) raid.addBuilding(at(17),C::Boathouse,28,base);
        return raid;
    };
    auto barred=attack(C::Bee,3,false);
    barred.addBuilding(at(17),C::Boathouse,28,2);
    bool attempted=false;
    for (int i=0;i<700;++i) {
        barred.update(.25,hero,land);
        const auto& f=barred.fighters()[1];
        attempted|=f.raiding;
        check(!f.sailing && !land.isWaterAt(f.position) &&
              TileModel::worldToTile(f.position.x,f.position.y).x<20,"Neither flying nor borrowing a rival's ship");
    }
    check(attempted && !barred.raiders(),"An inaccessible front does not leave a permanent raid alert");
    for (int base:VillageRoster::rivals) {
        land.addStructureFootprint(at(17),28);
        auto raid=attack(C::Guard,base,true);
        bool crossed=false,assembled=false,returned=false,fast=false;
        for (int i=0;i<1750 && raid.hall().health==10;++i) {
            const auto prior=raid.fighters()[1].position;
            const bool sailing=raid.fighters()[1].sailing;
            raid.update(.1,hero,land);
            const auto& ship=raid.ferry(base);
            const auto& unit=raid.fighters()[1];
            const auto& other=raid.fighters()[2];
            const auto p=unit.position;
            if (ship.phase==Battle::Ferry::Boarding) {
                assembled=true;
                check(!unit.sailing && !other.sailing && ship.position().x==ship.pier.water.x,
                      "The crew walks to a waiting hull");
            }
            if (ship.phase==Battle::Ferry::Returning && !returned) {
                check(!unit.sailing && !other.sailing && !land.isWaterAt(p) && !land.isWaterAt(other.position) &&
                      (p.x!=other.position.x || p.y!=other.position.y),"Unload on distinct dry spots");
                returned=true;
            }
            if (!unit.sailing) {
                check(!land.isWaterAt(p),"March only on dry land");
                continue;
            }
            check(other.sailing && !unit.walking && !unit.windup && ship.crew.size()==2 &&
                  p.x==other.position.x && p.y==other.position.y && land.isWaterAt(p) &&
                  ship.position().x==p.x && ship.position().y==p.y,"Both passengers travel aboard the same ship");
            if (sailing) {
                const auto step=std::hypot(p.x-prior.x,p.y-prior.y);
                check(step<15.7f,"Follow the channel without skipping bends");
                if (step>15.5f) fast=true;
                continue;
            }
            check(!crossed && assembled && WaterRoute::canBoard(land,ship.pier.shore,prior),
                  "A real boarding precedes the only launch");
            crossed=true;
            auto peace=raid;
            peace.setTruces(base);
            check(peace.fighters()[1].sailing && !peace.raiders() && peace.fighters()[1].position.x==p.x,
                  "A truce at sea does not teleport troops");
            for (int j=0;j<320;++j) peace.update(.1,hero,land);
            const auto& guard=peace.fighters()[1];
            check(!guard.sailing && std::hypot(guard.position.x-guard.home.x,guard.position.y-guard.home.y)<2,
                  "A withdrawing crew sails back and walks home");
            std::stringstream save;
            raid.writeBattle(save,hero,{});
            if (base==1) {
                std::istringstream orphaned(save.str().substr(0,save.str().find("NAVY1")));
                auto old=attack(unit.kind,base,true);
                check(old.readBattle(orphaned,hero,land,{}) && !old.fighters()[1].sailing &&
                      old.fighters()[1].position.x==old.fighters()[1].home.x && !old.raiders(),
                      "An old save cannot turn stranded units into ships");
            }
            auto restored=attack(unit.kind,base,true);
            check(restored.readBattle(save,hero,land,{}) && restored.fighters()[1].sailing && restored.raiders()==2 &&
                  restored.ferry(base).crew==ship.crew,"Loading on the river resumes one shared voyage");
            raid=std::move(restored);
        }
        check(crossed && fast && returned && raid.hall().health<10 && raid.ferry(base).phase==Battle::Ferry::Docked,
              "Sail around the headland, resume the siege on foot and return the empty hull");
        land.removeStructureFootprint(at(17));
    }
    // The first guard searches the entire wrong bank for a dry return
    // path. The next village must be able to march to its own pier meanwhile.
    Battle concurrent;
    concurrent.defend(hall);
    concurrent.addFighter(at(5),C::Guard,TroopLook::Standard,2);
    concurrent.addBuilding(at(6),C::Hall,35,1);
    concurrent.addFighter(at(10),C::Guard);
    concurrent.addFighter(at(11),C::Blade);
    concurrent.addBuilding(at(17),C::Boathouse,28);
    land.addStructureFootprint(at(17),28);
    for (int tick=0;tick<359;++tick) concurrent.update(.25,hero,land);
    concurrent.setGuardPost(0,at(38));
    for (int tick=0;tick<60 && !concurrent.ferry(1).atSea();++tick) concurrent.update(.25,hero,land);
    check(concurrent.ferry(1).atSea() && concurrent.ferry(1).crew.size()==2,
          "A blocked patrol cannot starve the next squad's route to its ship");
    land.removeStructureFootprint(at(17));

    TileModel narrow({},+[](int x,int){return x==20 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    Player watcher(renderer,&narrow);
    check(watcher.setFootPosition(at(72)),"Leave the narrow crossing clear");
    for (bool destroy:{true,false}) {
        auto raid=attack(C::Guard,1,true);
        narrow.addStructureFootprint(at(17),28);
        bool crossed=false,assembling=false;
        for (int tick=0;tick<800 && raid.hall().health==10;++tick) {
            raid.update(.25,watcher,narrow);
            if (!assembling && raid.ferry(1).phase==Battle::Ferry::Boarding) {
                assembling=true;
                if (destroy) raid.strike(3,100,narrow);
            }
            crossed|=raid.fighters()[1].sailing;
        }
        check(assembling && crossed!=destroy && (raid.hall().health<10)!=destroy,
              "Even a single water tile requires a working ship at departure");
        narrow.removeStructureFootprint(at(17));
    }
    TroopRoute shortcut;
    WaterRoute voyage;
    int budget=512;
    const auto pier=WaterRoute::berth(narrow,at(17));
    check(pier && shortcut.planRaid(narrow,at(10),at(12),budget,*pier,voyage) && voyage.channel.empty(),
          "Use a short dry route instead of sending the squad to a distant ship");

    TileModel enclosure({},+[](int x,int y){
        return std::abs(x-10)+std::abs(y-32)==1 ? Biome::ROCK : Biome::GRASS;
    });
    Player safe(renderer,&enclosure);
    check(safe.setFootPosition(at(72)),"Keep the hero outside the enclosure");
    Battle trapped;
    trapped.defend(hall);
    trapped.addBuilding(at(6),C::Hall,35,1);
    trapped.addFighter(at(10),C::Dragonfly);
    for (int i=0;i<400;++i) trapped.update(.25,safe,enclosure);
    const auto& unit=trapped.fighters()[1];
    check((trapped.takeSounds() & cue(Sound::Raid)) && !trapped.raiders() && !unit.sailing &&
          unit.position.x==at(10).x && unit.position.y==at(10).y && trapped.hall().health==10,
          "A raid trapped by rock ends without flying out or leaving an active alert");
}

void checkRaidPacts(SDL_Renderer* renderer) {
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(300,300);
    Player hero(renderer,&land);
    check(hero.setFootPosition({home.x,home.y-280}),"Keep the hero outside the raid route");
    Battle villages;
    villages.defend(home);
    const std::array<SDL_FPoint,4> camps{{{6000,0},{-6000,0},{0,6000},{0,-6000}}};
    std::array<std::size_t,VillageRoster::villageCount> halls{};
    for (int base:VillageRoster::rivals) {
        const auto d=camps[base-1];
        const SDL_FPoint camp{home.x+d.x,home.y+d.y};
        halls[base]=villages.fighters().size();
        villages.addBuilding(camp,C::Hall,35,base);
        for (auto unit:*VillageRoster::companies[base-1]) villages.addFighter(camp,unit.kind,unit.look,base);
    }
    // Jump to a later offensive without replaying the intervening battles.
    const auto wave=[&](int number){
        auto battle=villages;
        std::ostringstream out;
        battle.writeBattle(out,hero,{});
        auto state=out.str();
        const std::string start="DEFENCE2 0 90";
        check(state.starts_with(start),"Find the initial battle clock");
        state.replace(0,start.size(),"DEFENCE2 "+std::to_string(number)+" 25.25");
        std::istringstream in(state);
        check(battle.readBattle(in,hero,land,{}),"Start the countdown for a later wave");
        return battle;
    };
    auto early=wave(2);
    check(early.raidPlan().party.size()==3,"A lightly defended settlement gets solo patrols first");
    early.addFriendlyTower({home.x+100,home.y});
    check(early.raidPlan().orders.partner==4 && early.raidPlan().party.size()==6,
          "A defended settlement invites a joint attack from opposite sides");
    auto battle=wave(4);
    const auto veteran=halls[1]+8;
    battle.setFighterLevel(veteran,5);
    battle.update(.25,hero,land);
    const auto plan=battle.raidPlan();
    const auto warning=RaidAlert::current(battle);
    check(warning.seconds==25 && warning.base==1 && warning.partner==2 && warning.incoming==8 &&
          !warning.attackers && plan.party.front()==veteran,"Announce a flanking pact led by a veteran");
    const auto first=warning.target(battle);
    const auto second=warning.target(battle,first);
    check(first==veteran && second && battle.fighters()[*second].base==2 &&
          warning.target(battle,second)==first,"Cycle through both promised armies");
    check(std::any_of(plan.party.begin(),plan.party.end(),[&](auto i){return battle.fighters()[i].isGolem();}) &&
          std::any_of(plan.party.begin(),plan.party.end(),[&](auto i){return battle.fighters()[i].kind==C::Archer;}),
          "Send heavy troops with ranged support");
    std::stringstream save;
    battle.writeBattle(save,hero,{});
    auto invalid=save.str();
    const auto pact=invalid.find("RAID1 1 2 4");
    check(pact!=std::string::npos,"Persist the two announced villages and the squad limit");
    invalid.replace(pact,11,"RAID1 1 1 4");
    std::istringstream duplicate(invalid);
    check(!battle.readBattle(duplicate,hero,land,{}) && battle.raidPlan().party==plan.party,
          "Reject a village trying to send both squads without changing the pending attack");
    auto restored=villages;
    restored.setFighterLevel(veteran,5);
    check(restored.readBattle(save,hero,land,{}) && restored.raidPlan().party==plan.party,
          "Keep the announced pact when loading a countdown");
    auto disrupted=restored;
    disrupted.strike(halls[2],100,land);
    check(!disrupted.raidPlan().orders.partner && disrupted.raidPlan().party.size()==4,
          "A fallen partner cannot bring in a substitute after the warning");
    disrupted.setTruces(1);
    for (int i=0;i<100;++i) {
        disrupted.update(.25,hero,land);
        restored.update(.25,hero,land);
    }
    check(!disrupted.raiders() && disrupted.nextRaid()==25 && disrupted.approaching()==3,
          "Cancel a broken pact and warn before changing opponents");
    check(restored.raiders()==8 && restored.nextRaid()>25,"Both sides depart together on a single clock");
    auto peace=restored;
    check(!peace.makePeace(1) && !peace.makePeace(2) && peace.makePeace(4) &&
          !peace.makePeace(4) && !peace.allied(3) && peace.raiders()==8,
          "Neither attacking village accepts peace, an uninvolved village still can");
    std::stringstream pactSave;
    peace.writeBattle(pactSave,hero,{});
    auto signedVillage=villages;
    signedVillage.setFighterLevel(veteran,5);
    check(signedVillage.readBattle(pactSave,hero,land,{}) && signedVillage.allied(4) &&
          !signedVillage.allied(1) && !signedVillage.allied(3) && signedVillage.raiders()==8,
          "A treaty survives a reload without pacifying earlier villages");
    signedVillage.setTruces(1);
    check(signedVillage.allied(1) && signedVillage.allied(4) && !signedVillage.allied(2) &&
          signedVillage.raiders()==4,"Chronicle allies and paid treaties coexist");
    for (std::size_t i=0;i<restored.fighters().size();++i) {
        const auto& f=restored.fighters()[i];
        const bool sent=std::find(plan.party.begin(),plan.party.end(),i)!=plan.party.end();
        check(f.raiding==sent && !f.sailing,"Both announced groups leave their posts on foot");
    }
    std::stringstream flight;
    restored.writeBattle(flight,hero,{});
    check(battle.readBattle(flight,hero,land,{}) && battle.raiders()==8 &&
          RaidAlert::current(battle).partner==2,"Both halves of an active offensive survive loading");
    battle.setTruces(1);
    check(battle.raiders()==4 && RaidAlert::current(battle).base==2 && !RaidAlert::current(battle).partner,
          "Only the new story ally withdraws its forces on the march");
    auto late=wave(12);
    late.setHallLevel(10);
    late.update(.25,hero,land);
    for (int i=0;i<100;++i) late.update(.25,hero,land);
    check(late.raiders()==Battle::maxRaiders && !late.approaching(),"Surviving waves share the attack cap");
    for (int i=0;i<100;++i) late.update(.25,hero,land);
    check(late.raiders()==Battle::maxRaiders &&
          std::all_of(late.fighters().begin(),late.fighters().end(),[&](const auto& f){
              const float gap=std::hypot(f.position.x-home.x,f.position.y-home.y);
              return !f.sailing && (!f.raiding || (gap>4700 && gap<6000));
          }),"Both groups march at troop speed even on a long route");
    for (int base:VillageRoster::rivals)
        check(std::count_if(late.fighters().begin(),late.fighters().end(),[&](const auto& f){
            return f.base==base && !f.isBuilding() && !f.raiding;
        })>=2,"Even the largest pact retains a garrison at both villages");
    auto solo=wave(13);
    solo.setHallLevel(10);
    check(!solo.raidPlan().orders.partner && solo.raidPlan().party.size()==7,
          "A large solo wave separates late alliances");

    // Both armies reach the same defended road. A single hero must not
    // distract the whole formation while the hall stays untouched.
    Battle road;
    road.defend(home);
    std::array<Battle::Defender,1> guard{{{{home.x+100,home.y},5,5}}};
    std::stringstream state;
    state<<"DEFENCE2 5 100 10 0 5 0 "<<home.x+115<<' '<<home.y<<"\n0\n"
         <<"5 "<<home.x+100<<' '<<home.y<<"\n";
    for (int i=0;i<6;++i) {
        const SDL_FPoint post{home.x+150,home.y+i};
        road.addFighter(post,C::Guard,TroopLook::Standard,1+i%2);
        state<<"5 "<<post.x<<' '<<post.y<<" 1\n";
    }
    check(road.readBattle(state,hero,land,guard),"Load the mixed assault group");
    road.update(.1,hero,land,guard);
    std::array<int,3> assignments{};
    for (const auto& f:road.fighters()) {
        if (f.victim) ++assignments[*f.victim];
        else if (f.siegeTarget==0) ++assignments[2];
    }
    check(assignments==std::array{2,2,2},"Share defenders across villages and keep a pair on the hall");
}

void checkSorties(SDL_Renderer* renderer) {
    using Cause=Battle::RaidCause;
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(120,120);
    Player hero(renderer,&land);
    check(hero.setFootPosition(home),"Start the expedition at home");
    Battle villages;
    villages.defend(home);
    std::array<std::size_t,3> hall{};
    for (int base:{1,2}) {
        const SDL_FPoint camp{home.x+(base==1 ? -1800 : 1800),home.y};
        hall[base]=villages.fighters().size();
        villages.addBuilding(camp,C::Hall,35,base);
        villages.addBuilding(camp,C::Mine,25,base);
        for (auto unit:*VillageRoster::companies[base-1]) villages.addFighter(camp,unit.kind,unit.look,base);
    }

    auto raid=villages;
    const SDL_FPoint mine{home.x+480,home.y};
    raid.mineBuilt(mine);
    const auto warning=RaidAlert::current(raid);
    check(warning.cause==Cause::Expansion && warning.seconds==25 && warning.base==2 &&
          warning.incoming==2 && !warning.partner,"The closer village reacts to the new mine with a small patrol");
    for (int i=0;i<20;++i) raid.update(.25,hero,land);
    raid.mineBuilt({home.x-480,home.y});
    raid.strike(hall[1]+1,100,land);
    check(raid.approaching()==2 && raid.nextRaid()==20 && raid.raidCause()==Cause::Expansion,
          "Neither construction nor retaliation can replace an announced patrol");
    std::stringstream save;
    raid.writeBattle(save,hero,{});
    auto invalid=save.str();
    const auto event=invalid.find("SORTIE1 ");
    check(event!=std::string::npos && event<invalid.find('\n') && invalid.find("\n0\n")==invalid.find('\n'),
          "Keep the warning in the header and the tower count on the following line");
    invalid.replace(event,invalid.find('\n',event)-event,"SORTIE1 2 0 0 1");
    std::istringstream malformed(invalid);
    check(!raid.readBattle(malformed,hero,land,{}) && raid.nextRaid()==20,
          "A corrupted return clock cannot launch a surprise wave");
    auto restored=villages;
    check(restored.readBattle(save,hero,land,{}) && restored.raidCause()==Cause::Expansion &&
          restored.nextRaid()==20 && restored.approaching()==2,"Keep the cause and countdown on reload");
    for (int i=0;i<80;++i) restored.update(.25,hero,land);
    check(restored.raiders()==2 && restored.nextRaid()==65 && restored.approaching()==1,
          "The scheduled opening wave keeps its original time and village");
    auto assault=restored;
    for (int i=0;i<240 && assault.remainingPlayerHealth()==Battle::playerMaxHealth;++i)
        assault.update(.25,hero,land);
    check(assault.remainingPlayerHealth()<Battle::playerMaxHealth,
          "The mine response actually reaches and attacks the defending hero");
    for (std::size_t i=0;i<restored.fighters().size();++i) if (restored.fighters()[i].raiding) {
        check(!restored.fighters()[i].isLeader(),"A quick response never commits a boss");
        restored.strike(i,100,land);
    }
    std::stringstream quiet;
    restored.writeBattle(quiet,hero,{});
    check(raid.readBattle(quiet,hero,land,{}),"Load the interval between a sortie and the next wave");
    raid.mineBuilt(mine);
    check(!raid.raiders() && raid.nextRaid()==65,"Only one sortie is allowed per wave interval, even after loading");
    for (int i=0;i<260;++i) raid.update(.25,hero,land);
    check(raid.raiders()==3 && raid.nextRaid()==140,"Resume the regular patrol sequence after the detachment");
    for (int i=0;i<84;++i) raid.update(.25,hero,land);
    raid.mineBuilt(mine);
    check(raid.raidCause()==Cause::Regular && raid.nextRaid()==119,
          "An active main wave prevents another sortie");

    auto revenge=villages;
    revenge.strike(hall[2]+3,100,land);
    check(revenge.nextRaid()==90,"Losing a regular guard does not provoke retaliation");
    revenge.strike(hall[2]+1,100,land);
    check(revenge.raidCause()==Cause::Retaliation && revenge.approaching()==2,
          "Only the village that lost a building counterattacks");
    revenge.strike(hall[2],100,land);
    for (int i=0;i<100;++i) revenge.update(.25,hero,land);
    check(!revenge.raiders() && revenge.nextRaid()==65,"A destroyed hall cancels retaliation without a substitute");
    auto truce=villages;
    truce.strike(hall[1]+2,100,land);
    check(truce.raidCause()==Cause::Retaliation && truce.approaching()==1,"A fallen leader can provoke a counterattack");
    truce.setTruces(1);
    for (int i=0;i<100;++i) truce.update(.25,hero,land);
    check(!truce.raiders() && truce.approaching()==2,"No retaliation after a story truce");

    auto expedition=villages;
    const SDL_FPoint field{home.x,home.y+760};
    std::array<Battle::Defender,4> squad{{{field,4,4},{field,4,4},{home,4,4},{home,4,4}}};
    check(hero.setFootPosition(field),"Take the hero outside the village");
    for (int i=0;i<64;++i) expedition.update(.25,hero,land,squad);
    check(expedition.raidCause()==Cause::Regular,"Half the squad at home deters an opportunistic attack");
    squad[2].position=field;
    for (int i=0;i<59;++i) expedition.update(.25,hero,land,squad);
    check(expedition.raidCause()==Cause::Regular,"A brief absence is safe");
    std::stringstream journey;
    expedition.writeBattle(journey,hero,squad);
    auto loaded=villages;
    check(loaded.readBattle(journey,hero,land,squad),"Resume a scouting trip");
    loaded.update(.25,hero,land,squad);
    check(loaded.raidCause()==Cause::Exposed && loaded.nextRaid()==25,
          "The hero and most guards away for fifteen seconds expose the village");
}

void checkManualRecovery(SDL_Renderer* renderer) {
    TileModel land({},+[](int,int){return Biome::GRASS;});
    Player hero(renderer,&land);
    const auto hall=TileModel::tileToWorld(120,120);
    const SDL_FPoint barracks{hall.x+160,hall.y}, wall{hall.x+300,hall.y}, spawn{hall.x-150,hall.y};
    Battle battle;
    battle.defend(hall);
    battle.addHomeBuilding(barracks,C::Workshop,25);
    battle.addWall(wall);
    battle.setPlayerLevel(3);
    std::stringstream legacy;
    legacy<<"DEFENCE2 0 90 9 0 0 5 "<<barracks.x<<' '<<barracks.y<<"\n0 SITES1 1 0 8 -1 -1\n0 4\n";
    check(battle.readBattle(legacy,hero,land,{}),"Read a fallen hero and ruins with old countdowns");
    for (int i=0;i<360;++i) {
        battle.update(.25,hero,land);
        battle.treatWounded(.25,barracks,20,hero.getFootPosition(),{});
    }
    check(!battle.remainingPlayerHealth() && !battle.facility(C::Workshop)->health &&
          !battle.wall(0).health && battle.hall().health==9,"Neither waiting nor healing resumes old countdowns");
    std::stringstream save;
    battle.writeBattle(save,hero,{});
    check(battle.readBattle(save,hero,land,{}) &&
          !battle.remainingPlayerHealth(),"The fallen hero survives a save round trip without a timer");
    VillageSupplies supplies;
    std::vector<Battle::Defender> guards;
    VillageUpgrades levels(supplies,battle,guards);
    IsoBases bases;
    for (auto role:{C::Hall,C::Workshop,C::Mine,C::Depot}) bases.buildings.push_back({role,hall,false});
    supplies.update(60,bases,battle);
    check(!supplies.recallHero(battle,hero,spawn),"The ruined barracks cannot recall a hero");
    check(supplies.construct(C::BuilderHut,0) && !supplies.construct(C::BuilderHut,0),
          "A lost barracks does not block the first repair crew or unlock further construction");
    check(battle.repair(C::Workshop,0,land,hero.getFootPosition(),{}),"A fallen hero cannot block repair of a ruin");
    supplies.update(0,bases,battle);
    const int ore=supplies.economy().ore(0);
    const int price=supplies.economy().recruitPrice(0,VillageRoster::recruitKind(0));
    check(!levels.buy({VillageUpgrades::Squad,0}) && !supplies.recallHero(battle,hero,barracks) &&
          supplies.economy().ore(0)==ore,"No upgrading fallen heroes or charging for obstructed spawns");
    check(supplies.recallHero(battle,hero,spawn) && battle.remainingPlayerHealth()==battle.playerHealthLimit() &&
          hero.getFootPosition().x==spawn.x && !supplies.recallHero(battle,hero,spawn) &&
          supplies.economy().ore(0)==ore-price,"A manual recall charges once and keeps the hero's level");
}

void checkFacilityRaids(SDL_Renderer* renderer) {
    using U=VillageUpgrades;
    const auto hall=TileModel::tileToWorld(120,120);
    const SDL_FPoint site{hall.x+256,hall.y}, camp{hall.x+520,hall.y};
    for (auto kind:{C::Workshop,C::Mine,C::Depot,C::Infirmary,C::BuilderHut,C::Boathouse}) {
        TileModel land({},+[](int,int){return Biome::GRASS;});
        Player hero(renderer,&land);
        check(hero.setFootPosition({hall.x-270,hall.y}),"Leave the building approach clear");
        Battle raid;
        raid.defend(hall);
        raid.addBuilding(camp,C::Hall,35,1);
        raid.addFighter({site.x+56,site.y},C::Guard);
        raid.setFighterLevel(1,4);
        VillageSupplies supplies;
        std::vector<Battle::Defender> guards;
        U levels(supplies,raid,guards);
        const IsoBases::Placement building{kind,site,false};
        land.addStructureFootprint(site,building.buildingHalfWidth());
        const bool extra=kind==C::BuilderHut || kind==C::Boathouse;
        if (extra) levels.addSite(building);
        else raid.addHomeBuilding(site,kind,building.buildingHalfWidth());
        const U::Target target{U::Village,extra ? U::foundingSites : kind==C::Infirmary ? U::infirmarySlot : int(kind)};
        const auto capacity=levels.health(target).second;
        for (int i=0;i<420 && levels.health(target).first==capacity;++i) raid.update(.25,hero,land);
        check(levels.health(target).first==capacity-4 && raid.hall().health==raid.hall().maxHealth() &&
              raid.threatenedBuilding()==levels.defence(target.slot) &&
              !raid.lethalHallHitIn(1),"Raiders hit each accessible outbuilding before the distant hall");
        for (int i=0;i<60 && levels.health(target).first;++i) raid.update(.25,hero,land);
        check(!levels.health(target).first && levels.defence(target.slot)->collapseLeft>0 &&
              !levels.blocked(target).empty() && land.canOccupy(site) && raid.ending()==Battle::Ending::None,
              "Ruins stop upgrades, open the foundation and do not end the game");
        check(!raid.repair(kind,0,land,hero.getFootPosition(),{}),"A raider prevents immediate reconstruction");
        raid.strike(1,100,land);
        std::stringstream save;
        raid.writeBattle(save,hero,{});
        land.addStructureFootprint(site,building.buildingHalfWidth());
        check(raid.readBattle(save,hero,land,{}) && !levels.health(target).first && land.canOccupy(site) &&
              !levels.defence(target.slot)->collapseLeft,"Load a ruin without replaying its collapse");
        IsoBases bases;
        for (auto role:{C::Hall,C::Workshop,C::Mine,C::Depot}) bases.buildings.push_back({role,hall,false});
        supplies.update(60,bases,raid);
        if (kind==C::Depot || kind==C::Mine) {
            check(!supplies.economy().running(0) && !supplies.economy().ore(0),"Ruined terminals stop ore deliveries");
            check(!supplies.economy().constructionPrice(C::BuilderHut) && supplies.construct(C::BuilderHut,0),
                  "Without income the player can still place the first hut by hand");
            bases.buildings.push_back({C::BuilderHut,hall,false});
            supplies.update(0,bases,raid);
            check(!supplies.construct(C::BuilderHut,0) && !levels.health(target).first,
                  "The emergency crew is unique and must still be ordered to repair");
        }
        bases.allies.push_back({C::Worker,hall,false});
        guards.push_back({site,0,5});
        if (kind==C::Workshop) check(!supplies.replace(0,bases,guards),"A ruined barracks cannot replace troops");
        if (kind==C::Infirmary) {
            guards[0].health=1;
            raid.treatWounded(15,site,1,hall,guards);
            check(guards[0].health==1,"A ruined infirmary cannot heal");
        }
        guards[0].position=hall;
        for (int i=0;i<360;++i) raid.update(.25,hero,land,guards);
        check(!levels.health(target).first && land.canOccupy(site),"A safe ruin stays open without a repair order");
        if (kind==C::BuilderHut) {
            VillageBuilder worker(target.slot,site,false);
            check(worker.assign(target.slot,levels,land),"A surviving builder can restore the hut");
            for (int i=0;i<200 && levels.health(target).first<capacity;++i)
                worker.update(.1,levels,raid,land,hero.getFootPosition(),guards);
            check(levels.health(target).first==capacity,"Builder restores all HP of its own hut");
        } else {
            check(raid.repair(kind,0,land,hero.getFootPosition(),guards) && levels.health(target).first==1,
                  "Only the first hammer hit reopens the facility");
        }
        check(!land.canOccupy(site),"Repair restores the solid foundation");
        supplies.update(12,bases,raid);
        check(supplies.economy().running(0) && supplies.economy().ore(0)>0,"Ore deliveries resume after repair");
        if (kind==C::Workshop) check(supplies.replace(0,bases,guards),"Repair enables recruitment again");
    }
}

void checkMineSabotage(SDL_Renderer* renderer) {
    using U=VillageUpgrades;
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(120,120);
    const SDL_FPoint camp{home.x+1000,home.y},first{home.x+152,home.y},second{home.x+450,home.y+248};
    Player hero(renderer,&land);
    check(hero.setFootPosition({home.x-256,home.y}),"Keep the hero away from the mine");
    Battle raid;
    raid.defend(home);
    raid.addHomeBuilding(first,C::Mine,28);
    land.addStructureFootprint(first,28);
    raid.addBuilding(camp,C::Hall,35,1);
    for (int i=0;i<5;++i) raid.addFighter(camp,C::Guard);
    VillageSupplies supplies;
    std::vector<Battle::Defender> guards;
    U levels(supplies,raid,guards);
    IsoBases bases;
    for (auto k:{C::Hall,C::Workshop,C::Depot}) bases.buildings.push_back({k,home,false});
    bases.buildings.push_back({C::Mine,first,false});
    supplies.update(100,bases,raid);
    check(supplies.construct(C::Mine,192),"Pay for a second mine");
    bases.buildings.push_back({C::Mine,second,false});
    levels.addSite(bases.buildings.back());
    land.addStructureFootprint(second,28);
    supplies.update(8,bases,raid);
    const U::Target target{U::Village,U::foundingSites};
    check(levels.buy(target) && levels.health(target)==std::pair{8,8},"Upgrading a new mine increases its actual durability");
    raid.mineBuilt(second);
    const auto reload=[&] {
        std::stringstream save;
        raid.writeBattle(save,hero,{});
        check(raid.readBattle(save,hero,land,{}),"Save and reload the mine objective");
    };
    reload();
    for (int i=0;i<100;++i) raid.update(.25,hero,land);
    check(raid.threatenedBuilding()==raid.facility(C::Mine,1),"Select the construction site even far off the hall approach");
    reload();
    for (int i=0;i<160 && levels.health(target).first;++i) raid.update(.25,hero,land);
    supplies.update(0,bases,raid);
    const auto& economy=supplies.economy();
    const auto line=economy.mineLine(0,1);
    check(!levels.health(target).first && levels.health({U::Village,C::Mine}).first==6 &&
          economy.running(0) && !economy.running(line) && economy.orePerSecond(0)==2.5,
          "Destroy only the newly built mine and stop only its production");
    for (std::size_t i=0;i<raid.fighters().size();++i) if (raid.fighters()[i].raiding) raid.strike(i,100,land);
    check(raid.repair(C::Mine,1,land,hero.getFootPosition(),{}),"Rebuild the second mine by its own site number");
    supplies.update(0,bases,raid);
    check(economy.running(line) && economy.orePerSecond(0)>5 && levels.health(target)==std::pair{1,8},
          "Restore its cart and upgraded output without granting full health");
}

void checkWoodland(SDL_Renderer* renderer) {
    const auto biome=+[](int x,int) {
        return x<48 ? Biome::SHALLOW_WATER : x<80 ? Biome::FOREST : Biome::SNOW;
    };
    TileModel land({},biome), again({},biome);
    std::array<std::set<TileModel::Tree::Size>,12> seen{};
    TileModel sample({},biome);
    TileRenderer view(renderer,sample);
    bool grove=false;
    int adjacent=0,matching=0,trees=0,isolated=0;
    for (int y=48;y<88;++y) for (int x=40;x<120;++x) {
        const int id=y*TILE_SIZE+x;
        const auto tree=land.tree(id);
        const auto copy=again.tree(id);
        check(bool(tree)==bool(copy),"The same region always produces the same woodland");
        if (!tree) continue;
        ++trees;
        bool neighbour=false;
        for (const int step:{1,-1,TILE_SIZE,-TILE_SIZE}) {
            if (const auto next=land.tree(id+step)) {
                neighbour=true;
                ++adjacent;
                if (next->art==tree->art) ++matching;
            }
        }
        if (!neighbour) ++isolated;
        check(x>=48 && !land.stairsAt(x,y) && !land.isWaterAt(tree->foot),
              "Trunks stay clear of water and stairs");
        check(tree->art>=0 && tree->art<12 && (tree->art>=6)==(x>=80) &&
              tree->art==copy->art && tree->size==copy->size &&
              tree->foot.x==copy->foot.x && tree->foot.y==copy->foot.y,
              "Tree art and root offsets are stable, with winter art in snow");
        if (!seen[tree->art].contains(tree->size) && sample.tree(id)) {
            // Isolate a specimen so adjacent crowns cannot intercept the click.
            for (int j=-3;j<=3;++j) for (int i=-3;i<=3;++i)
                if (i || j) sample.reserveTrees(TileModel::tileToWorld(x+i,y+j),6,3);
            const auto p=tree->foot;
            const float top=p.y-sample.getElevationAtWorld(p.x,p.y)-tree->height();
            const auto hit=view.treeAt({p.x+1,top+13});
            check(hit && hit->id==id,"A worker can select the upper crown of each tree size");
            check(!view.treeAt({p.x-tree->size/2+1,top+1}),"Clear crown corners are not clickable");
            seen[tree->art].insert(tree->size);
        }
        if (x<79 && land.tree(id+1) && land.tree(id+TILE_SIZE) && land.tree(id+TILE_SIZE+1))
            grove=true;
    }
    check(isolated*10<trees && matching*3>adjacent,
          "Forest and snow form connected groves with locally dominant species");
    check(grove && std::all_of(seen.begin(),seen.end(),[](const auto& sizes){return sizes.size()==3;}),
          "All six summer and winter species grow in three sizes in contiguous stands");
    const auto tree=land.treeIn(TileModel::tileToWorld(64,64),160,160);
    check(tree && !land.chop(tree->id) && land.tree(tree->id),"An initial blow leaves the tree standing");
    std::stringstream save;
    land.writeTrees(save);
    VillageSupplies supplies;
    Battle battle;
    std::vector<Battle::Defender> allies;
    VillageUpgrades levels{supplies,battle,allies};
    VillageBuilder logger(5,tree->foot,false);
    logger.motion=VillageBuilder::Chopping;
    logger.treeId=tree->id;
    const auto trunk=logger.lampTarget(levels,land);
    check(trunk && trunk->x==tree->foot.x && trunk->y==tree->foot.y,"The axe lamp targets the tree trunk");
    check(again.readTrees(save) && !again.chop(tree->id) && again.chop(tree->id) &&
          !again.chop(tree->id) && !again.treeIn(tree->foot,1,1),
          "Partial hits resume and only the third hit yields wood");
    check(!logger.lampTarget(levels,again),"A tree felled by another builder stops catching light");
    std::istringstream bad("WOODLAND1 2 17 1 17 2");
    check(!again.readTrees(bad) && again.felled(tree->id),"Duplicate tree records cannot overwrite progress");
}

void checkBuilders(SDL_Renderer* renderer) {
    const auto hall=TileModel::tileToWorld(30,30);
    const SDL_FPoint tower{hall.x+128,hall.y},hut{hall.x-164,hall.y};
    TileModel land({},+[](int,int){return Biome::GRASS;});
    for (const auto& building : std::array<IsoBases::Placement,3>{{
            {C::Hall,hall,false},{C::Tower,tower,false},{C::BuilderHut,hut,false}}})
        land.addStructureFootprint(building.foot,building.buildingHalfWidth());
    Player hero(renderer,&land);
    for (int rank : {1,20}) {
        Battle approach;
        approach.defend(hall);
        approach.addFriendlyTower(tower);
        approach.setFriendlyTowerLevel(0,rank);
        const SDL_FPoint p{tower.x+165,tower.y};
        approach.addFighter(p,C::Guard);
        std::stringstream state;
        state<<"DEFENCE2 1 50 9 0 5 0 "<<hall.x-230<<' '<<hall.y<<"\n1 "
             <<approach.friendlyTower(0).health<<"\n5 "<<p.x<<' '<<p.y<<" 1\n";
        check(approach.readBattle(state,hero,land,{}),"Place an incoming guard between the two tower radii");
        approach.update(.05,hero,land);
        check(approach.fighters()[0].siegeTarget==(rank==1?0:-2),
              "Raiders divert early only when the upgraded tower can reach them");
    }
    Battle raid;
    raid.defend(hall);
    raid.addFriendlyTower(tower);
    std::ostringstream data;
    data<<"DEFENCE2 1 50 9 0 5 0 "<<hall.x-230<<' '<<hall.y<<"\n1 8\n";
    for (int dy : {-6,6,0}) {
        const SDL_FPoint p{tower.x+46,tower.y+dy};
        raid.addFighter(p,C::Guard);
        raid.setFighterLevel(raid.fighters().size()-1,3);
        data<<"9 "<<p.x<<' '<<p.y<<" 1\n";
    }
    std::istringstream loaded(data.str());
    check(raid.readBattle(loaded,hero,land,{}) && raid.friendlyTower(0).health==8,
          "Load the saved health of the watchtower");
    auto restored=raid;
    raid.update(.05,hero,land);
    check(std::count_if(raid.fighters().begin(),raid.fighters().end(),[](const auto& f){
        return f.siegeTarget==-2;
    })==2,"Only two raiders split off to clear a tower on the approach");
    for (int i=0;i<100 && raid.friendlyTower(0).health;++i) raid.update(.1,hero,land);
    check(raid.friendlyTower(0).health==0 && !raid.friendlyTower(0).shotTime && land.canOccupy(tower),
          "Raider attacks silence the tower, cancel projectiles and open the foundation");
    check(raid.friendlyTower(0).collapseLeft>0,"A tower plays its collapse after its collision is gone");
    auto immediate=raid;
    for (int i=0;i<3;++i) immediate.strike(i,100,land);
    check(immediate.repair(C::Tower,0,land,hero.getFootPosition(),{}) && !immediate.friendlyTower(0).collapseLeft,
          "Repairing a fresh ruin interrupts the collapse");
    land.removeStructureFootprint(tower);
    std::ostringstream save;
    raid.writeBattle(save,hero,{});
    land.addStructureFootprint(tower,25);
    std::istringstream bad("DEFENCE2 1 50 9 0 5 0 0 960 1 9\n");
    check(!restored.readBattle(bad,hero,land,{}) && restored.friendlyTower(0).health==8,
          "Excess tower health cannot overwrite the battle");
    std::istringstream resume(save.str());
    check(restored.readBattle(resume,hero,land,{}) && !restored.friendlyTower(0).health && land.canOccupy(tower),
          "A destroyed tower stays out of service across reloads");
    for (int i=0;i<5;++i) restored.update(.1,hero,land);
    check(!restored.friendlyTower(0).shotTime && !restored.repair(C::Tower,0,land,hero.getFootPosition(),{}),
          "A ruin cannot fire, and reconstruction waits for the raiders to leave");
    for (int i=0;i<3;++i) restored.strike(i,100,land);
    for (int i=0;i<360;++i) restored.update(.25,hero,land);
    check(!restored.friendlyTower(0).health && land.canOccupy(tower),"A fallen tower stays down after combat");

    VillageSupplies supplies;
    std::vector<Battle::Defender> allies;
    VillageUpgrades levels{supplies,restored,allies};
    levels.addSite({C::BuilderHut,hut,false});
    constexpr int hutSlot=VillageUpgrades::foundingSites;
    VillageBuilder builder(hutSlot,hut,false),other(hutSlot,hut,true);
    check(!builder.assign(1,levels,land) && !builder.assign(27,levels,land) &&
          builder.assign(3,levels,land) && other.assign(0,levels,land),
          "Each builder can take an independent job, only at damaged defences");
    auto tick=[&](VillageBuilder& worker) {
        worker.update(.1f,levels,restored,land,hero.getFootPosition(),allies);
        check(land.canOccupy(worker.position),"Builders walk around the hall and stay outside restored foundations");
    };
    auto manual=builder;
    check(!manual.moveTo(hall,land) && manual.target==3,
          "An invalid ground order leaves the current repair intact");
    for (int i=0;i<120 && manual.motion!=VillageBuilder::Hammering;++i) tick(manual);
    const auto repairLight=manual.lampTarget(levels,land);
    check(repairLight && repairLight->x==tower.x && repairLight->y==tower.y,
          "The light points at the damaged tower during repairs");
    const SDL_FPoint rally{hall.x+128,hall.y+145},block{rally.x,hall.y+82};
    check(manual.motion==VillageBuilder::Hammering && manual.moveTo(rally,land) && manual.target==-1,
          "A ground order interrupts an active repair");
    const auto pathLight=manual.lampTarget(levels,land);
    check(pathLight && pathLight->y>manual.position.y &&
          std::abs(std::hypot(pathLight->x-manual.position.x,pathLight->y-manual.position.y)-48)<.01f,
          "A movement order redirects the lamp a short distance ahead");
    land.addStructureFootprint(block,25);
    for (int i=0;i<90;++i) tick(manual);
    land.removeStructureFootprint(block);
    check(manual.motion==VillageBuilder::Idle && manual.position.x==rally.x && manual.position.y==rally.y &&
          !restored.friendlyTower(0).health,"A new obstacle reroutes the builder to the order, not back to the hut");
    check(!manual.lampTarget(levels,land),"No light target remains after arrival");
    std::ostringstream parked;
    manual.write(parked);
    std::istringstream atRest(parked.str()),old("128 1105 -1 0"),badGoal("128 1105 -1 0 999999 0");
    VillageBuilder loadedWorker(hutSlot,hut,false);
    check(!loadedWorker.read(badGoal,levels,land) && loadedWorker.read(atRest,levels,land),
          "Saved ground orders must be inside the map");
    tick(loadedWorker);
    check(loadedWorker.motion==VillageBuilder::Idle && loadedWorker.position.x==rally.x &&
          loadedWorker.position.y==rally.y && loadedWorker.assign(3,levels,land),
          "A parked builder stays put across a reload and can take a fresh repair");
    std::istringstream prior("128 1105 -1 0 128 1105");
    check(!loadedWorker.read(old,levels,land) && !loadedWorker.read(prior,levels,land),
          "Builder records require both a ground order and a tree target field");
    for (int i=0;i<18;++i) tick(builder);
    std::ostringstream enRoute;
    builder.write(enRoute);
    VillageBuilder resumed(hutSlot,hut,false);
    std::istringstream saved(enRoute.str()),corrupt("0 900 999 0");
    check(!resumed.read(corrupt,levels,land) && resumed.read(saved,levels,land) && resumed.target==3 &&
          std::abs(resumed.position.x-builder.position.x)<.01f,"An interrupted walk resumes with the same target");
    bool hammered=false,heardContact=false;
    for (int i=0;i<310;++i) {
        tick(resumed);
        tick(other);
        hammered|=resumed.motion==VillageBuilder::Hammering;
        if (resumed.toolContact) {
            check(resumed.motion==VillageBuilder::Hammering && resumed.cel()==5,"Hammer cue at tool contact");
            heardContact=true;
        }
    }
    check(hammered && heardContact && restored.hall().health==10 && restored.friendlyTower(0).health==8 && !land.canOccupy(tower) &&
          resumed.target==-1 && resumed.motion==VillageBuilder::Idle && resumed.position.x==resumed.home.x &&
          other.motion==VillageBuilder::Idle && !resumed.assign(3,levels,land),
          "The crew repairs the hall and tower to capacity, then returns home");
    // A diagonal run leaves just a narrow strip clear on each side.
    const SDL_FPoint wall{hall.x-64,hall.y-96};
    for (int i : {0,-1,1}) {
        const SDL_FPoint p{wall.x+32*i,wall.y+16*i};
        levels.addSite({C::Wall,p,false});
        land.addStructureFootprint(p,18);
    }
    std::ostringstream wallData;
    wallData<<"DEFENCE2 1 50 10 0 5 0 "<<hall.x-230<<' '<<hall.y<<"\n1 8\n7 0\n10 0\n10 0\n";
    for (const auto& foe : restored.fighters())
        wallData<<0<<' '<<foe.position.x<<' '<<foe.position.y<<" 0\n";
    std::istringstream missingStones(wallData.str());
    check(restored.readBattle(missingStones,hero,land,{}) && other.assign(hutSlot+1,levels,land),
          "A damaged segment remains accessible in a tight diagonal row");
    for (int i=0;i<180;++i) tick(other);
    check(restored.wall(0).health==10 && other.motion==VillageBuilder::Idle,
          "The builder repairs a wall without clipping neighbouring foundations");
    restored.addFighter({tower.x+50,tower.y},C::Guard);
    restored.update(.1,hero,land);
    check(restored.friendlyTower(0).shotTime>0,"A repaired tower resumes firing");
}

void checkTowers(SDL_Renderer* renderer, TileModel& arena, Player& hero, SDL_FPoint home) {
    Battle attack;
    check(hero.setFootPosition({home.x+230,home.y}),"Move the hero outside tower range");
    attack.addBuilding(home,C::Tower,25,1);
    attack.addBuilding({home.x-90,home.y},C::Tower,25,2);
    attack.addFighter({home.x-45,home.y},C::Shield,TroopLook::Standard,2);
    std::array allies{Battle::Defender{{home.x+140,home.y},4,4}};
    for (int i=0;i<20;++i) attack.update(0.05,hero,arena,allies);
    check(allies[0].health==4 && attack.fighters()[2].health==7,"No long-range or inter-village damage");

    allies[0].position.x = home.x+100;
    attack.update(0.05,hero,arena,allies);
    attack.update(0.15,hero,arena,allies);
    check(attack.fighters()[0].shotTime>0 && attack.fighters()[1].shotTime==0 && allies[0].health==4,
          "Only the nearby tower shoots, with damage delayed until impact");
    check(attack.takeSounds()==cue(Sound::TowerShot),"A launched projectile has a separate sound from its impact");
    SDL_SetRenderDrawColor(renderer,0,0,0,255);
    SDL_RenderClear(renderer);
    StrategySprites::Atlas towers(renderer,C::Tower);
    attack.renderTowerShots(renderer,arena,towers,1,80-home.x,160-home.y);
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
    check(allies[0].health==3 && attack.fighters()[0].shotTarget.x==home.x+100,
          "A tower shot ends at its last in-range aim when the target escapes");
    allies[0].position.x = home.x+100;
    attack.strike(0,8,arena);
    attack.revive(0);
    for (int i=0;i<20;++i) attack.update(0.1,hero,arena,allies);
    check(!attack.health() && allies[0].health==3,"Destroyed towers stop attacking and cannot be recruited");

    Battle defense;
    defense.addFriendlyTower(home);
    defense.addFighter({home.x+60,home.y},C::Guard,TroopLook::Standard,1);
    defense.addFriendlyTower({home.x-260,home.y});
    defense.addFighter({home.x-220,home.y},C::Guard,TroopLook::Standard,2);
    for (int i=0;i<6;++i) defense.update(0.1,hero,arena);
    check(defense.health()==4 && defense.fighters()[1].health==4,
          "The original and a newly built tower independently defend their own surroundings");
    defense.strike(0,4,arena);
    defense.revive(0);
    const auto& guard = defense.fighters()[0];
    check(guard.health==5 && guard.base==1 && guard.look==TroopLook::Standard && guard.position.x==home.x+60,
          "An enemy recruit retains its base, post and drawing");

    Battle upgrade;
    upgrade.addFriendlyTower(home);
    upgrade.addFighter({home.x+60,home.y},C::Shield,TroopLook::Standard,1);
    upgrade.setFriendlyTowerLevel(0,10);
    upgrade.update(.05,hero,arena);
    const auto& tower = upgrade.friendlyTower(0);
    check(tower.shotTime>0 && tower.shotLevel==10,"The turret launches the current level's projectile");
    upgrade.setFriendlyTowerLevel(0,20);
    check(tower.shotTime>0 && tower.shotLevel==10,"Upgrading keeps the in-flight projectile intact");
    for (int i=0;i<40 && tower.shotLevel==10;++i) upgrade.update(.05,hero,arena);
    check(tower.shotTime>0 && tower.shotLevel==20,"The next shot uses the upgraded projectile");
}

void checkStomp(TileModel& arena, Player& hero, SDL_FPoint home) {
    for (float endX : {25.0f,75.0f,-25.0f}) {
        Battle battle;
        battle.addFighter(home,C::Guard,TroopLook::Brummfels,2);
        check(hero.setFootPosition({home.x+25,home.y}),"Place the hero within stomp range");
        std::array allies{Battle::Defender{{home.x+28,home.y},4,4}};
        battle.update(0.05,hero,arena,allies);
        const auto& boss=battle.fighters()[0];
        check(boss.attackVariant==0 && boss.windup>0 && boss.health>Battle::enemyMaxHealth,"Boss prepares a stomp");
        check(boss.windup>1.6f && Battle::stompDuration>4.8f,"The stomp keeps the full heavy lift and recovery");
        for (int i=0;i<40 && boss.windup>0.05f;++i) battle.update(0.05,hero,arena,allies);
        check(battle.remainingPlayerHealth()==battle.playerHealthLimit() && boss.windup>0,"No damage before sole contact");
        check(!battle.takeSounds(),"No impact sound during the lift");
        check(hero.setFootPosition({home.x+endX,home.y}),"Stay, retreat or dodge behind the raised foot");
        battle.update(0.10,hero,arena,allies);
        const int expected=battle.playerHealthLimit()-(endX==25?2:0);
        check(battle.takeSounds()==(cue(Sound::Stomp)|(endX==25 ? cue(Sound::Hit) : 0)),
              "Foot lands audibly even on a miss, but only damage adds the hit sound");
        const auto frame=RosterSprites::brummfels.clips[5].frame(1-boss.strikeAnimation/Battle::stompDuration);
        check(battle.remainingPlayerHealth()==expected && frame==24,"Recheck range and side at sole contact");
        for (int i=0;i<62;++i) battle.update(0.05,hero,arena,allies);
        check(!battle.takeSounds(),"Do not repeat stomp sounds during recovery");
        check(boss.strikeAnimation>0 && battle.remainingPlayerHealth()==expected && allies[0].health==4 && boss.shotTime==0 && boss.position.x==home.x,
              "Brummfels completes recovery without retargeting, chasing or dealing follow-up damage");
    }
    Battle heavy;
    heavy.addFighter(home,C::Guard,TroopLook::Brummfels,2);
    check(hero.setFootPosition({home.x+90,home.y}),"Place hero beyond stomp range");
    for (int i=0;i<10;++i) heavy.update(0.1,hero,arena);
    check(std::abs(heavy.getPosition().x-home.x-16)<0.01f,"Heavy gait covers exactly one stride per second");
}

void checkEnemyAttacks(SDL_Renderer* renderer, TileModel& arena, Player& hero, SDL_FPoint home) {
    check(hero.setFootPosition({home.x+230,home.y}),"Move the hero outside the encounter");
    StrategySprites::Atlas atlas(renderer);
    const auto test = [&](VillageRoster::Unit unit) {
        if (unit.look==TroopLook::Brummfels) return;
        const bool vines=unit.kind==C::DarkMarshal;
        const bool ranged=unit.kind==C::Archer || C::flying(unit.kind);
        const float reach=vines?82.0f:unit.kind==C::Archer?92.0f:ranged?76.0f:Battle::strikeRange;
        Battle battle;
        battle.addFighter(home,unit.kind,unit.look);
        const auto& enemy=battle.fighters().front();
        const int hit=unit.kind==C::Dragonfly ? 2 : 1;
        std::array allies{Battle::Defender{{home.x+reach+1,home.y},8,8}};
        battle.update(0,hero,arena,allies);
        check(enemy.windup==0,"No windup outside the unit's own attack range");
        for (int variant=0;variant<(vines?5:3);++variant) {
            allies[0].position.x=home.x+reach;
            for (int i=0;i<40 && enemy.windup==0;++i) battle.update(0.05,hero,arena,allies);
            check(enemy.windup>0 && enemy.attackVariant==variant && enemy.shotTarget.x==home.x+reach,
                  "Each attack variant starts on the selected target at maximum range");
            const float length=Battle::attackDuration(unit.kind,variant,true);
            check(length>=0.95f && enemy.windup==length*0.5f,"The full clip sets the enemy's windup");
            allies[0].position.x-=5;
            for (int i=0;i<40 && enemy.windup>0.05f;++i) battle.update(0.05,hero,arena,allies);
            check(enemy.windup>0 && allies[0].health==8-variant*hit,"No damage before contact");
            check(!battle.takeSounds(),"Do not sound a weapon while winding up");
            battle.update(0.05,hero,arena,allies);
            const auto weapon=Battle::attackSound(unit.kind,unit.look);
            check(battle.takeSounds()==(cue(weapon)|cue(Sound::Hit)),"Match the weapon and impact to the contact frame");
            const float aim=home.x+reach-(vines?0:5);
            check(enemy.strikeAnimation==length*0.5f && enemy.shotTime==0 && enemy.shotTarget.x==aim
                  && allies[0].health==8-(variant+1)*hit,"One hit on the aimed target, with vines fixed to the original ground");
            if (ranged) {
                SDL_SetRenderDrawColor(renderer,0,0,0,255);
                SDL_RenderClear(renderer);
                const float y=home.y-arena.getElevationAtWorld(aim,home.y)-22;
                battle.renderEnemy(enemy,renderer,arena,atlas,1,240-aim,180-y);
                const SDL_Rect sample{237,177,7,7};
                SDL_Surface* image=SDL_RenderReadPixels(renderer,&sample);
                check(image!=nullptr,"Read the ranged hit frame");
                bool visible=false;
                for (int row=0;row<image->h;++row) for (int col=0;col<image->w;++col) {
                    Uint8 r,g,b,a;
                    if (SDL_ReadSurfacePixel(image,col,row,&r,&g,&b,&a) && r && g && b) visible=true;
                }
                SDL_DestroySurface(image);
                check(visible,"The ranged strike reaches the defender's torso on the damage frame");
            }
            allies[0].position.x=home.x-115;
            battle.update(0.1,hero,arena,allies);
            check(enemy.position.x==home.x && !enemy.walking && enemy.heading.x>0 && enemy.shotTarget.x==aim,
                  "The attacker finishes the strike without sliding, turning or redirecting it");
        }
    };
    for (const auto& unit : VillageRoster::marshal) test(unit);
    for (const auto& unit : VillageRoster::golem) test(unit);
    for (const auto& unit : VillageRoster::bee) test(unit);
    for (const auto& unit : VillageRoster::dragonfly) test(unit);
    check(Battle::attackSound(C::Bee)==Sound::Bolt && Battle::attackSound(C::Dragonfly)==Sound::Laser &&
          Battle::attackSound(C::DarkMarshal)==Sound::DarkBeam,"Leaders have distinct attack sounds");
}
}

void checkVillageCombat(SDL_Renderer* renderer) {
    checkInfirmary();
    TileModel arena(Selection{},+[](int,int){return Biome::GRASS;});
    const auto home=TileModel::tileToWorld(20,20);
    Player hero(renderer,&arena);
    checkWoodland(renderer);
    checkFollowUp(renderer);
    checkWallConnections(renderer);
    checkRaids(renderer);
    checkRaidCrossings(renderer);
    checkRaidPacts(renderer);
    checkSorties(renderer);
    checkFacilityRaids(renderer);
    checkMineSabotage(renderer);
    checkManualRecovery(renderer);
    checkBuilders(renderer);
    checkTowers(renderer,arena,hero,home);
    checkStomp(arena,hero,home);
    checkEnemyAttacks(renderer,arena,hero,home);

    TileModel channel(Selection{},+[](int x,int){return x==20 ? Biome::SHALLOW_WATER : Biome::GRASS;});
    Player across(renderer,&channel);
    check(across.setFootPosition(TileModel::tileToWorld(21,20)),"Start across a river");
    Battle sky;
    const auto bank=TileModel::tileToWorld(19,20);
    sky.addFighter(bank,C::Bee,TroopLook::Standard,1);
    for (int i=0;i<20;++i) sky.update(0.05,across,channel);
    check(sky.remainingPlayerHealth()==sky.playerHealthLimit()-1 && sky.getPosition().x==bank.x,"Flying enemies can attack across water");
    sky.strike(0,100,channel);
    for (int i=0;i<60;++i) {
        sky.update(.25,across,channel);
        sky.treatWounded(.25f,bank,1,across.getFootPosition(),{});
    }
    check(sky.remainingPlayerHealth()==sky.playerHealthLimit(),"The flower hero recovers after leaving combat near the hut");

    Battle siege;
    const auto distant=TileModel::tileToWorld(34,20);
    arena.addStructureFootprint(distant,35);
    arena.addStructureFootprint(TileModel::tileToWorld(22,20),35);
    siege.addBuilding(distant,C::Hall,35,2);
    const auto step=siege.approach(0,home,arena,true);
    check((step.x!=home.x || step.y!=home.y) && arena.canOccupy(step),
          "A blocked approach continues towards a hall beyond the local pathfinding window");

    Battle falls;
    for (auto kind : {C::Mine,C::Depot,C::Hall,C::Workshop,C::Tower,C::BuilderHut,C::Wall}) {
        const auto i=falls.fighters().size();
        falls.addBuilding(TileModel::tileToWorld(30+int(i),30),kind,18,i%2 ? 1 : 2);
        falls.setFighterLevel(i,20);
        falls.takeSounds();
        falls.strike(i,1,arena);
        check(falls.takeSounds()==cue(Sound::StoneHit),"A damaged building emits only a masonry impact");
        check(!falls.fighters()[i].collapseLeft,"Damage alone does not collapse a building");
        falls.strike(i,1000,arena);
        check(falls.takeSounds()==(cue(Sound::StoneHit)|cue(Sound::Collapse)),"Rubble starts with the fatal hit");
        check(falls.fighters()[i].collapseLeft==Battle::collapseDuration,"Every fatal hit starts a full clip");
        falls.update(.1,hero,arena);
    }
    const auto first=falls.fighters().front().collapseLeft;
    falls.strike(0,1000,arena);
    check(first>0 && first<falls.fighters().back().collapseLeft && falls.fighters().front().collapseLeft==first,
          "Overlapping collapses advance independently and cannot restart on another hit");
    for (int i=0;i<6;++i) falls.update(.25,hero,arena);
    for (const auto& building:falls.fighters())
        check(!building.health && !building.collapseLeft,"A finished collapse leaves the building disabled");
}
