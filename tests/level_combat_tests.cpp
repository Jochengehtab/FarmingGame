#include <array>
#include <cstdio>
#include <cstdlib>
#include "game/model/ally_attack.h"
#include "game/model/building_levels.h"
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

// The same flat field, direct orders and contact frames at three update rates.
// A melee start and an approach from bow range exercise both kinds of regulars.
void checkFieldBalance(Player& observer,TileModel& arena,SDL_FPoint home,float tick) {
    constexpr int size=VillageRoster::home.size();
    std::array<int,size> won{};
    int battles=0;
    for (int level=1;level<=FigureLevels::maximum;++level) {
        const auto recruit=[&](int slot) {
            const int hp=Battle::Defender::startingHealth(VillageRoster::home[slot].kind);
            Battle::Defender unit{{home.x,home.y+30*slot},hp,hp};
            unit.setLevel(level);
            return unit;
        };
        const int standard=5+2*(level-1);
        Battle leaders;
        leaders.setPlayerLevel(level);
        check(leaders.playerHealthLimit()>=2*standard,"Flower hero has at least twice a regular's HP");
        for (const auto* company:VillageRoster::companies) {
            const auto captain=company->front();
            leaders.addFighter(home,captain.kind,captain.look);
            leaders.setFighterLevel(leaders.fighters().size()-1,level);
            const auto& boss=leaders.fighters().back();
            check(boss.health>=2*standard && boss.health<=3*standard && boss.strikeDamage()<standard,
                  "Leaders are sturdier without one-shotting equal-level troops");
            for (int i=1;i<=VillageRoster::companySize;++i) for (float gap:{24.f,92.f}) {
                const auto rival=company->at(i);
                for (int slot=0;slot<size;++slot) {
                    Battle duel;
                    std::array allies{recruit(slot)};
                    duel.addFighter({home.x+gap,allies[0].position.y},rival.kind,rival.look);
                    duel.setFighterLevel(0,level);
                    AllyAttack action;
                    for (int step=0;step*tick<15 && duel.health() && allies[0].health;++step) {
                        if (!action.engage(tick,VillageRoster::home[slot].kind,allies[0],0,duel,arena))
                            allies[0].position.x+=74*tick;
                        duel.update(tick,observer,arena,allies);
                    }
                    check(!duel.health() || !allies[0].health,"A duel finishes from melee or bow range");
                    won[slot]+=!duel.health();
                    check(duel.health()<=level && allies[0].health<=level+2,
                          "A regular duel ends within a hit plus the shield's two bonus HP");
                }
                // Rotate every company through four adjacent posts and attack the nearest opponent.
                Battle skirmish;
                std::array squad{recruit(0),recruit(1),recruit(2),recruit(3)};
                std::array<AllyAttack,size> attacks{};
                for (int slot=0;slot<size;++slot) {
                    const auto foe=company->at(1+(i-1+slot)%VillageRoster::companySize);
                    skirmish.addFighter({home.x+gap,squad[slot].position.y},foe.kind,foe.look);
                    skirmish.setFighterLevel(slot,level);
                }
                const auto defending=[&]{
                    return std::any_of(squad.begin(),squad.end(),[](auto& unit){return unit.health>0;});
                };
                const auto& foes=skirmish.fighters();
                for (int step=0;step*tick<30 && skirmish.alive() && defending();++step) {
                    for (int slot=0;slot<size;++slot) {
                        auto& unit=squad[slot];
                        if (!unit.health) continue;
                        const auto distance=[&](const auto& foe) {
                            return foe.health ? std::hypot(foe.position.x-unit.position.x,foe.position.y-unit.position.y) : 1e6f;
                        };
                        const auto target=std::ranges::min_element(foes,{},distance);
                        if (!target->health) break;
                        if (attacks[slot].engage(tick,VillageRoster::home[slot].kind,unit,target-foes.begin(),skirmish,arena)) continue;
                        const float fraction=74*tick/distance(*target);
                        unit.position.x+=(target->position.x-unit.position.x)*fraction;
                        unit.position.y+=(target->position.y-unit.position.y)*fraction;
                    }
                    skirmish.update(tick,observer,arena,squad);
                }
                check(!skirmish.alive() || !defending(),"A four-on-four exchange reaches a decision");
                int hp=0;
                for (const auto& unit:squad) hp+=unit.health;
                for (const auto& foe:foes) hp+=foe.health;
                battles+=defending();
                check(hp<=2*standard,"Even the winning formation loses at least half its health");
            }
        }
    }
    constexpr int cases=2*VillageRoster::companySize*VillageRoster::rivals.size()*FigureLevels::maximum;
    for (int wins:won) check(wins>=cases/4 && wins<=cases*3/4,"Each role wins and loses regular matchups");
    check(battles>=cases/4 && battles<=cases*3/4,"Both armies can win equal-level group fights");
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
        battle.setPlayerLevel(6);
        battle.setPlayerLevel(7);
        check(battle.playerLevel()==6 && battle.playerHealthLimit()==33,"The hero stops at level six");
        battle.addBuilding(at(60),C::Hall,35);
        battle.addBuilding(at(-76),C::Workshop,30);
        battle.setFighterLevel(0,2);
        battle.requestStrike(spin);
        for (int i=0;i<80 && battle.health()==12;++i) {
            hero.update(0.05);
            battle.update(0.05,hero,arena);
        }
        check(battle.health()==(spin?5:6) && battle.fighters()[1].health==(spin?0:7),
              "Hero damage preserves the extra spin damage and reach");
    }

    Player hero(renderer,&arena);
    check(hero.setFootPosition(at(300)),"Keep the hero outside the encounter");
    for (float tick:{1.f/30,1.f/60,1.f/120}) checkFieldBalance(hero,arena,home,tick);
    // Resolve real projectiles in both directions for every tower/training pair.
    for (int tower=1;tower<=BuildingLevels::maximum;++tower) {
        const auto fire=[&](Battle& battle,std::span<Battle::Defender> allies={}) {
            for (int i=0;i<6;++i) battle.update(.1,hero,arena,allies);
        };
        const float radius=125.f+4*(tower-1);
        for (float x : {radius,radius+1}) {
            Battle defence;
            defence.addFriendlyTower(home);
            defence.setFriendlyTowerLevel(0,tower);
            defence.addFighter(at(-x),C::Guard);
            fire(defence);
            check((defence.health()<Battle::enemyMaxHealth)==(x==radius),"Home tower respects its range boundary");

            Battle rival;
            rival.addBuilding(home,C::Tower,25);
            rival.setFighterLevel(0,tower);
            check(rival.threatened(at(x))==(x==radius),"Danger checks match the rival tower's actual reach");
            std::array target{Battle::Defender{at(x),10,10}};
            fire(rival,target);
            check((target[0].health<10)==(x==radius),"Rival tower respects its range boundary");
        }
        Battle escape;
        escape.addBuilding(home,C::Tower,25);
        escape.setFighterLevel(0,tower);
        std::array runner{Battle::Defender{at(radius),10,10}};
        escape.update(.1,hero,arena,runner);
        check(escape.fighters()[0].shotTime>0,"Tower launches at the edge");
        runner[0].position=at(radius+1);
        fire(escape,runner);
        check(runner[0].health==10,"Leaving range during projectile flight avoids the hit");
        const auto checkHits=[&](const auto& shoot) {
            int previous=0;
            for (int rank=1;rank<=FigureLevels::maximum;++rank) {
                const auto [full,remaining]=shoot(rank);
                check(remaining>0 && remaining<full,"One tower shot wounds a fresh target without killing it");
                const int damage=full-remaining;
                check(damage<=(full+1)/2 && damage<=BuildingLevels::damage(tower),"Respect health and tower damage limits");
                const int hits=(full+damage-1)/damage;
                check(hits>previous,"Each training level survives more shots from the same tower");
                previous=hits;
            }
        };
        const auto hostile=[&](int base) {
            Battle battle;
            battle.addBuilding(at(60),C::Tower,25,base);
            battle.setFighterLevel(0,tower);
            return battle;
        };
        for (int base : {1,2}) {
            check(hero.setFootPosition(home),"Hero enters rival tower range");
            checkHits([&](int rank) {
                auto battle=hostile(base);
                battle.setPlayerLevel(rank);
                fire(battle);
                return std::pair{battle.playerHealthLimit(),battle.remainingPlayerHealth()};
            });
            check(hero.setFootPosition(at(300)),"Hero leaves the tower to the squad");
            for (const auto& unit:VillageRoster::home) checkHits([&](int rank) {
                auto battle=hostile(base);
                const int hp=Battle::Defender::startingHealth(unit.kind);
                std::array allies{Battle::Defender{home,hp,hp}};
                allies[0].setLevel(rank);
                fire(battle,allies);
                return std::pair{allies[0].maxHealth,allies[0].health};
            });
        }
        const auto checkRival=[&](VillageRoster::Unit unit,int base) {
            checkHits([&](int rank) {
                Battle battle;
                battle.addFriendlyTower(home);
                battle.setFriendlyTowerLevel(0,tower);
                battle.addFighter(at(40),unit.kind,unit.look,base);
                battle.setFighterLevel(0,rank);
                fire(battle);
                return std::pair{battle.fighters()[0].maxHealth(),battle.health()};
            });
        };
        for (int base:VillageRoster::rivals)
            for (auto unit:*VillageRoster::companies[base-1]) checkRival(unit,base);
    }

    Battle volley;
    for (int i=0;i<2;++i) {
        volley.addFriendlyTower(at(i*100.f));
        volley.setFriendlyTowerLevel(i,20);
    }
    volley.addFighter(at(50),C::Guard);
    for (int i=0;i<6;++i) volley.update(.1,hero,arena);
    check(volley.health()==2,"Simultaneous towers cannot erase a guard in one volley");
    for (int i=0;i<10;++i) volley.update(.1,hero,arena);
    check(volley.health()==0,"The next volley can finish a wounded guard");

    Battle incoming;
    for (int i=0;i<2;++i) {
        incoming.addBuilding(at(i ? -80 : 80),C::Tower,25);
        incoming.addFighter(at(i ? -30 : 30),C::Guard);
    }
    std::array target{Battle::Defender{home,5,5}};
    for (int i=0;i<14;++i) incoming.update(.05,hero,arena,target);
    check(target[0].health==2,"Both melee contacts count while simultaneous tower shots share one hit");

    Battle defense;
    for (float x : {0.0f,-240.0f}) {
        defense.addFriendlyTower(at(x));
        defense.addFighter(at(x+40),C::Guard);
    }
    defense.setFriendlyTowerLevel(1,3);
    check(defense.friendlyTowerLevel(0)==1 && defense.friendlyTowerLevel(1)==3,"Read individual tower levels");
    for (int i=0;i<6;++i) defense.update(0.1,hero,arena);
    check(defense.health()==4 && defense.fighters()[1].health==3,"Only the upgraded tower deals extra damage");

    Battle fortress;
    fortress.addFriendlyTower(home);
    fortress.setFriendlyTowerLevel(0,20);
    fortress.setFriendlyTowerLevel(0,21);
    fortress.addFighter(at(40),C::Guard);
    fortress.setFighterLevel(0,3);
    fortress.setFighterLevel(0,7);
    for (int i=0;i<6;++i) fortress.update(0.1,hero,arena);
    check(fortress.friendlyTowerLevel(0)==20 && fortress.fighters()[0].level==3 && fortress.health()==7,
          "A level three guard blocks two of the strongest tower's four damage");

    const auto checkEnemy=[&](VillageRoster::Unit unit) {
        Battle battle;
        battle.addFighter(home,unit.kind,unit.look);
        const int base=battle.health();
        battle.strike(0,1,arena);
        battle.setFighterLevel(0,3);
        const auto& enemy=battle.fighters()[0];
        const int full=base+(enemy.isLeader()?8:4);
        check(enemy.health==full-1 && enemy.maxHealth()==full,"Fighter upgrades preserve wounds and base HP");
        std::array allies{Battle::Defender{at(25),9,9}};
        for (int i=0;i<80 && allies[0].health==9;++i) battle.update(0.05,hero,arena,allies);
        const int damage=enemy.isGolem()?6:unit.kind==C::Dragonfly?5:unit.kind==C::DarkMarshal?4:3;
        check(allies[0].health==9-damage,"Slower leader attacks compensate for longer animations");
        battle.strike(0,enemy.health,arena);
        battle.revive(0);
        const bool boss=enemy.isGolem() || unit.kind==C::DarkMarshal || C::flying(unit.kind);
        check(enemy.level==3 && enemy.health==(boss?0:base+4),"Only regular guards return at their saved level");
    };
    for (const auto* company:VillageRoster::companies) for (const auto& unit:*company) checkEnemy(unit);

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
    check(siege.remainingPlayerHealth()==siege.playerHealthLimit()-1 && siege.health()==12,"Hostile towers gain HP and damage");
    siege.setPlayerLevel(3);
    check(siege.remainingPlayerHealth()==siege.playerHealthLimit()-1,"Leveling a wounded hero preserves damage");
    for (int i=0;i<600;++i) siege.update(0.1,hero,arena);
    check(hero.getFootPosition().x==home.x && !siege.remainingPlayerHealth() &&
          siege.fighters()[1].health==6,"Losing the hero neither respawns him nor resets wounded enemy posts");
    siege.strike(0,3,arena);
    siege.setFighterLevel(0,4);
    check(siege.health()==9 && siege.fighters()[0].maxHealth()==14,"Upgrading a damaged rival tower cannot heal it");
}
