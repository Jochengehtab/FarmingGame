#include "skeleton_encounter.h"
#include "game/model/entities/player.h"
#include "game/model/tile_model.h"
#include "game/model/building_levels.h"
#include <cmath>
#include <istream>
#include <limits>
#include <ostream>

using C=StrategyCampaign;

void SkeletonEncounter::advanceCollapses(float seconds) {
    const auto advance=[seconds](Fighter& f) {
        if (f.collapseLeft>0) f.collapseLeft=std::max(0.f,f.collapseLeft-seconds);
    };
    advance(stronghold);
    for (auto& site:walls) advance(site);
    for (auto& site:friendlyTowers) advance(site);
    for (auto& site:enemies) advance(site);
}

void SkeletonEncounter::defend(SDL_FPoint hall) {
    stronghold={hall,hall,C::Hall};
    stronghold.base=0;
    stronghold.buildingHalfWidth=35;
    stronghold.health=stronghold.maxHealth();
}

void SkeletonEncounter::setHallLevel(int next) {
    changeLevel(stronghold.level,stronghold.health,next,BuildingLevels::maximum);
}

void SkeletonEncounter::addWall(SDL_FPoint foot) {
    auto& w=walls.emplace_back();
    w.kind=C::Wall;
    w.position=w.home=foot;
    w.buildingHalfWidth=18;
    w.base=0;
    w.health=w.maxHealth();
}

void SkeletonEncounter::setWallLevel(int index,int next) {
    auto& w=walls.at(index);
    if (!BuildingLevels::valid(next)) return;
    if (w.health>0) w.health+=4*(next-w.level);
    w.level=next;
}

void SkeletonEncounter::treatWounded(float elapsed,SDL_FPoint hut,int level,SDL_FPoint hero,std::span<Defender> allies) {
    const bool raid=raiders()>0;
    heroTreatment.update(elapsed,hut,level,raid,hero,playerHealth,playerHealthLimit(),playerHitCooldown);
    for (auto& ally:allies)
        ally.treatment.update(elapsed,hut,level,raid,ally.position,ally.health,ally.maxHealth,ally.hitCooldown);
}

int SkeletonEncounter::raiders() const {
    return static_cast<int>(std::count_if(enemies.begin(),enemies.end(),[](const Fighter& f){
        return f.health>0 && f.raiding;
    }));
}

// Include overlapping swings that are only lethal together. Re-evaluate each
// tick so a repair or a tower killing an attacker can still avert the fall.
float SkeletonEncounter::lethalHallHitIn(float horizon) const {
    if (!stronghold.isBuilding() || stronghold.health<=0) return 0;
    const auto attacking=[](const Fighter& f) {
        return f.health>0 && f.raiding && f.siegeTarget==0 && !f.victim && f.windup>0;
    };
    float first=0;
    for (const auto& hit:enemies) {
        if (!attacking(hit) || hit.windup>horizon || (first && hit.windup>=first)) continue;
        int remaining=stronghold.health;
        for (const auto& f:enemies)
            if (attacking(f) && f.windup<=hit.windup) remaining-=f.siegeDamage();
        if (remaining<=0) first=hit.windup;
    }
    return first;
}

// Only advance the recovery poses. Combat and the saved outcome are final.
void SkeletonEncounter::finishHallStrike(float seconds) {
    if (outcome==Ending::None) return;
    stronghold.hitFlash=std::max(0.f,stronghold.hitFlash-seconds);
    for (auto& f:enemies) {
        f.hitFlash=std::max(0.f,f.hitFlash-seconds);
        f.strikeAnimation=std::max(0.f,f.strikeAnimation-seconds);
    }
}

void SkeletonEncounter::setTruces(int count) {
    if (count==truces) return;
    truces=count;
    if (target && allied(enemies[*target].base)) cancelTarget();
    for (auto& f:enemies) {
        if (!allied(f.base)) continue;
        f.victim.reset();
        f.windup=f.strikeAnimation=f.shotTime=0;
        f.siegeTarget=-1;
        if (f.airborne) f.position=f.home;
        f.airborne=f.raiding=false;
    }
}

int SkeletonEncounter::approaching() const {
    for (std::size_t offset=0;offset<VillageRoster::rivals.size();++offset) {
        const int base=VillageRoster::rivals[(wave+offset)%VillageRoster::rivals.size()];
        if (allied(base)) continue;
        bool hall=false,army=false;
        for (const auto& f : enemies) {
            if (f.base!=base || f.health<=0) continue;
            if (f.kind==C::Hall) hall=true;
            if (!f.isBuilding() && !f.raiding) army=true;
        }
        if (hall && army) return base;
    }
    return 0;
}

// The countdown and the actual departure must identify the same patrol.
std::vector<std::size_t> SkeletonEncounter::raidParty(int base) const {
    std::vector<std::size_t> party;
    if (!base || allied(base)) return party;
    const int limit=std::min(5,3+wave/static_cast<int>(VillageRoster::rivals.size()));
    const bool patrol=wave==0 && std::any_of(enemies.begin(),enemies.end(),[base](const Fighter& f) {
        return f.base==base && f.health>0 && !f.isBuilding() && !f.isLeader();
    });
    for (std::size_t i=0;i<enemies.size() && int(party.size())<limit;++i) {
        const auto& f=enemies[i];
        if (f.base!=base || f.isBuilding() || f.health<=0 || f.raiding) continue;
        if (patrol && f.isLeader()) continue;
        if (distance(f.home,stronghold.position)>4000 && (f.victim || f.windup>0 || f.strikeAnimation>0 || f.hitFlash>0)) continue;
        party.push_back(i);
    }
    return party;
}

bool SkeletonEncounter::safeToRebuild(const Fighter& site, SDL_FPoint hero, std::span<const Defender> allies) const {
    // Don't seal the breach around a soldier or rebuild under the attacking force.
    return distance(hero,site.position)>=36 &&
        std::none_of(allies.begin(),allies.end(),[&](const auto& a){
            return a.health>0 && distance(a.position,site.position)<36;
        }) && std::none_of(enemies.begin(),enemies.end(),[&](const Fighter& f){
            return !allied(f.base) && f.health>0 && !f.isBuilding() && distance(f.position,site.position)<120;
        });
}

bool SkeletonEncounter::repair(C::Kind kind, int index, TileModel& terrain, SDL_FPoint hero,
                               std::span<const Defender> allies) {
    if (outcome!=Ending::None || index<0) return false;
    Fighter* site=nullptr;
    if (kind==C::Hall && !index && stronghold.isBuilding() && stronghold.health>0) site=&stronghold;
    if (kind==C::Wall && std::size_t(index)<walls.size()) site=&walls[index];
    if (kind==C::Tower && std::size_t(index)<friendlyTowers.size()) site=&friendlyTowers[index];
    if (!site || site->health>=site->maxHealth()) return false;
    if (!site->health) {
        if (!safeToRebuild(*site,hero,allies)) return false;
        terrain.addStructureFootprint(site->position,site->buildingHalfWidth);
        site->collapseLeft=0;
        site->cooldown=0;
    }
    ++site->health;
    return true;
}

void SkeletonEncounter::updateDefence(float elapsed,TileModel& terrain,Player& player,std::span<Defender> allies) {
    const auto foot=player.getFootPosition();
    for (auto& w : walls) {
        w.hitFlash=std::max(0.f,w.hitFlash-elapsed);
        if (w.health>0) continue;
        w.cooldown=std::max(0.f,w.cooldown-elapsed);
        if (w.cooldown>0 || !safeToRebuild(w,foot,allies)) continue;
        w.health=w.maxHealth();
        terrain.addStructureFootprint(w.position,w.buildingHalfWidth);
    }
    if (!stronghold.isBuilding()) return;
    if (knockedOut>0) {
        knockedOut=std::max(0.f,knockedOut-elapsed);
        if (!knockedOut) {
            player.setFootPosition(playerSpawn);
            playerHealth=playerHealthLimit();
            playerHitCooldown=2;
        }
    }
    stronghold.hitFlash=std::max(0.f,stronghold.hitFlash-elapsed);
    if (allied(VillageRoster::rivals.back())) return;
    waveClock=std::max(0.f,waveClock-elapsed);
    if (waveClock>0) return;
    const int base=approaching();
    if (!base) return;
    for (const auto i:raidParty(base)) {
        auto& f=enemies[i];
        const bool distant=distance(f.home,stronghold.position)>4000;
        f.airborne=distant;
        if (distant && target && &enemies[*target]==&f) cancelTarget();
        f.raiding=true;
        sounds|=cue(Sound::Raid);
        f.retreating=false;
        f.marchTime=0;
    }
    ++wave;
    waveClock=std::max(75.f,150.f-10.f*std::min(wave,8));
}

// A remote garrison flies to the outskirts, then uses ordinary siege AI.
// The final approach remains outside the entire 640-unit building radius.
void SkeletonEncounter::flyRaid(Fighter& f,TileModel& terrain,float elapsed) {
    const auto hall=stronghold.position;
    const float d=distance(f.position,hall);
    const float speed=distance(f.home,hall)/18;
    const float step=std::min(d,speed*elapsed);
    if (d-step>1200) {
        f.position={std::lerp(f.position.x,hall.x,step/d),std::lerp(f.position.y,hall.y,step/d)};
        return;
    }
    const auto tile=TileModel::worldToTile(hall.x,hall.y);
    float best=std::numeric_limits<float>::max();
    SDL_FPoint landing{};
    for (int y=-38;y<=38;++y) for (int x=-38;x<=38;++x) {
        const auto p=TileModel::tileToWorld(tile.x+x,tile.y+y);
        const float gap=distance(p,hall);
        if (gap<700 || gap>1200) continue;
        const float score=distance(p,f.position)+3*std::max(0.f,920-gap);
        if (score>=best || !dry(terrain,p) || !terrain.fitsSurface(p,false) || terrain.treeIn(p,14,10)) continue;
        if (std::any_of(enemies.begin(),enemies.end(),[&](const Fighter& other){
            return other.health>0 && !other.airborne && distance(p,other.position)<48;
        })) continue;
        best=score;
        landing=p;
    }
    f.airborne=false;
    if (best==std::numeric_limits<float>::max()) {
        f.position=f.home;
        f.raiding=false;
    } else f.position=landing;
}

// A raid spans several village widths. Search the connected region once per
// waypoint, then walk to the farthest visible tile of that route.
SDL_FPoint SkeletonEncounter::marchWaypoint(Fighter& f,TileModel& terrain,SDL_FPoint goal) {
    if (f.marchTime>0 && distance(f.position,f.marchPoint)>2) return f.marchPoint;
    if (clearPath(terrain,f.position,goal,true)) return goal;
    // Throttle failed searches when an enclosed fighter cannot leave its tile.
    if (f.marchTime>0 && distance(f.marchPoint,f.position)<.1f) return f.position;
    f.marchTime=1.5f;
    const auto tile=TileModel::worldToTile(f.position.x,f.position.y);
    constexpr int radius=72,side=2*radius+1,center=side*radius+radius;
    const int x0=int(std::round(tile.x))-radius,y0=int(std::round(tile.y))-radius;
    const auto pos=[&](int i){return TileModel::tileToWorld(x0+i%side,y0+i/side);};
    std::vector<int> parent(side*side,-1), queue{center};
    parent[center]=center;
    int best=center;
    float remaining=distance(f.position,goal);
    for (std::size_t i=0;i<queue.size();++i) {
        const int at=queue[i];
        const auto p=at==center?f.position:pos(at);
        const float gap=distance(p,goal);
        if (gap<remaining) { best=at;remaining=gap; }
        if (gap<48 && clearPath(terrain,p,goal,true)) {best=at;break;}
        if (at%side==0 || at%side==side-1 || at/side==0 || at/side==side-1) continue;
        for (int next : {at+1,at-1,at+side,at-side}) {
            if (parent[next]!=-1 || !clearPath(terrain,p,pos(next),true)) continue;
            parent[next]=at;
            queue.push_back(next);
        }
    }
    while (best!=center && !clearPath(terrain,f.position,pos(best),true)) best=parent[best];
    f.marchPoint=best==center?movementWaypoint(terrain,f.position,goal,true):pos(best);
    if (distance(f.position,f.marchPoint)<.1f) f.marchTime=.25f;
    return f.marchPoint;
}

bool SkeletonEncounter::siege(Fighter& f,TileModel& terrain,float elapsed) {
    if (f.windup<=0 && f.strikeAnimation<=0) {
        const int previous=f.siegeTarget;
        f.siegeTarget=0;
        // Breach the first segment blocking the approach. Ignore walls behind the attacker.
        const auto goal=attackPoint(stronghold,f.position);
        const float gap=distance(goal,f.position);
        float nearest=100;
        for (std::size_t i=0;i<walls.size();++i) {
            const auto& w=walls[i];
            const float dx=w.position.x-f.position.x,dy=w.position.y-f.position.y;
            const float d=distance(w.position,f.position);
            if (w.health<=0 || d>=nearest || gap<1) continue;
            const float x=(goal.x-f.position.x)/gap,y=(goal.y-f.position.y)/gap;
            if (dx*x+dy*y<0 || dx*x+dy*y>gap+12 || std::abs(dy*x-dx*y)>26) continue;
            if (!clearPath(terrain,f.position,attackPoint(w,f.position),true)) continue;
            nearest=d;
            f.siegeTarget=1+int(i);
        }
        // Split off at most two attackers for a threat on the approach.
        // Keep walls and a hall already within striking distance as priorities.
        if (f.siegeTarget==0 && gap>strikeRange) {
            nearest=towerRange;
            for (std::size_t i=0;i<friendlyTowers.size();++i) {
                const auto& tower=friendlyTowers[i];
                const float dx=tower.position.x-f.position.x,dy=tower.position.y-f.position.y;
                const float d=distance(tower.position,f.position);
                const float x=(goal.x-f.position.x)/gap,y=(goal.y-f.position.y)/gap;
                if (!tower.health || d>=nearest || dx*x+dy*y<0 || dx*x+dy*y>gap ||
                    std::abs(dy*x-dx*y)>60 || !clearPath(terrain,f.position,attackPoint(tower,f.position),true))
                    continue;
                const int target=-2-int(i);
                if (std::count_if(enemies.begin(),enemies.end(),[&](const Fighter& other){
                    return &other!=&f && other.health>0 && other.raiding && other.siegeTarget==target;
                })>=2) continue;
                nearest=d;
                f.siegeTarget=target;
            }
        }
        if (previous!=f.siegeTarget) f.marchTime=0;
    }
    auto& building=f.siegeTarget>0 ? walls.at(f.siegeTarget-1) :
                   f.siegeTarget<=-2 ? friendlyTowers.at(-2-f.siegeTarget) : stronghold;
    const auto p=attackPoint(building,f.position);
    if (!updateEnemy(f,terrain,p,building.health>0,true,elapsed) || building.health<=0) return false;
    sounds|=cue(Sound::StoneHit);
    building.hitFlash=.22f;
    building.health=std::max(0,building.health-f.siegeDamage());
    if (building.health>0) return false;
    sounds|=cue(Sound::Collapse);
    building.collapseLeft=collapseDuration;
    if (&building!=&stronghold) {
        terrain.removeStructureFootprint(building.position);
        building.shotTime=0;
        building.victim.reset();
        building.cooldown=building.kind==C::Wall ? 60.f : 0.f;
        return false;
    }
    outcome=playerHealth>0 ? Ending::Escape : f.base==2 ? Ending::Awakening : Ending::Pardon;
    return true;
}

void SkeletonEncounter::writeBattle(std::ostream& out,const Player& hero,std::span<const Defender> allies) const {
    if (!stronghold.isBuilding()) return;
    const auto p=hero.getFootPosition();
    out<<"DEFENCE2 "<<wave<<' '<<waveClock<<' '<<stronghold.health<<' '<<int(outcome)<<' '
       <<playerHealth<<' '<<knockedOut<<' '<<p.x<<' '<<p.y<<'\n';
    out<<friendlyTowers.size();
    for (const auto& t:friendlyTowers) out<<' '<<t.health;
    out<<'\n';
    for (const auto& w:walls) out<<w.health<<' '<<w.cooldown<<'\n';
    for (const auto& a:allies) out<<a.health<<' '<<a.position.x<<' '<<a.position.y<<'\n';
    for (const auto& f:enemies) out<<f.health<<' '<<f.position.x<<' '<<f.position.y<<' '<<f.raiding<<'\n';
}

bool SkeletonEncounter::readBattle(std::istream& in,Player& hero,TileModel& terrain,std::span<Defender> allies) {
    std::string tag;
    int end;
    SDL_FPoint point;
    const auto valid=[](SDL_FPoint p){
        auto t=TileModel::worldToTile(p.x,p.y);
        return t.x>=-.5f && t.y>=-.5f && t.x<TILE_SIZE && t.y<TILE_SIZE;
    };
    auto saved=*this;
    auto units=std::vector<Defender>(allies.begin(),allies.end());
    if (!(in>>tag>>saved.wave>>saved.waveClock>>saved.stronghold.health>>end
            >>saved.playerHealth>>saved.knockedOut>>point.x>>point.y) || tag!="DEFENCE2" ||
        saved.wave<0 || saved.wave>100000000 || !(saved.waveClock>=0 && saved.waveClock<=150) ||
        saved.stronghold.health<0 || saved.stronghold.health>stronghold.maxHealth() ||
        end<0 || end>3 || (end==0)!=(saved.stronghold.health>0) ||
        saved.playerHealth<0 || saved.playerHealth>playerHealthLimit() || !valid(point) ||
        !(saved.knockedOut>=0 && saved.knockedOut<=25) || (saved.playerHealth==0)!=(saved.knockedOut>0)) return false;
    saved.outcome=static_cast<Ending>(end);
    std::size_t count;
    if (!(in>>count) || count!=saved.friendlyTowers.size()) return false;
    for (auto& tower:saved.friendlyTowers)
        if (!(in>>tower.health) || tower.health<0 || tower.health>tower.maxHealth()) return false;
    for (auto& w:saved.walls)
        if (!(in>>w.health>>w.cooldown) || w.health<0 || w.health>w.maxHealth() ||
            !(w.cooldown>=0 && w.cooldown<=60)) return false;
    for (auto& a:units)
        if (!(in>>a.health>>a.position.x>>a.position.y) || a.health<0 || a.health>a.maxHealth || !valid(a.position)) return false;
    for (auto& f:saved.enemies) {
        if (!(in>>f.health>>f.position.x>>f.position.y>>f.raiding) || f.health<0 ||
            f.health>f.maxHealth() || !valid(f.position)) return false;
        if (f.isBuilding() && (distance(f.position,f.home)>0.01f || f.raiding)) return false;
        // The airborne leg ends at 1200, so its saved position is sufficient to resume it.
        f.airborne=f.raiding && distance(f.home,stronghold.position)>4000 &&
                   distance(f.position,stronghold.position)>1200;
    }
    saved.advanceCollapses(collapseDuration);
    *this=std::move(saved);
    std::copy(units.begin(),units.end(),allies.begin());
    for (const auto& t:friendlyTowers) if (!t.health) terrain.removeStructureFootprint(t.position);
    for (const auto& w:walls) if (!w.health) terrain.removeStructureFootprint(w.position);
    for (const auto& f:enemies) if (f.isBuilding() && !f.health) terrain.removeStructureFootprint(f.home);
    if (!hero.setFootPosition(point)) hero.setFootPosition(playerSpawn);
    return true;
}
