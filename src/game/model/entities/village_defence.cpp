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
    for (auto& site:facilities) advance(site);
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

void SkeletonEncounter::addHomeBuilding(SDL_FPoint foot,C::Kind kind,float halfWidth) {
    if (kind==C::Wall) return addWall(foot);
    if (kind==C::Tower) return addFriendlyTower(foot);
    if (kind!=C::Workshop && kind!=C::Depot && kind!=C::Mine && kind!=C::Infirmary &&
        kind!=C::BuilderHut && kind!=C::Boathouse) return;
    auto& site=facilities.emplace_back(foot,foot,kind);
    site.base=0;
    site.buildingHalfWidth=halfWidth;
    site.health=site.maxHealth();
}

int SkeletonEncounter::facilityIndex(C::Kind kind,int number) const {
    for (std::size_t i=0;i<facilities.size();++i)
        if (facilities[i].kind==kind && number--==0) return int(i);
    return -1;
}

const SkeletonEncounter::Fighter* SkeletonEncounter::facility(C::Kind kind,int number) const {
    const int i=facilityIndex(kind,number);
    return i<0 ? nullptr : &facilities[i];
}

void SkeletonEncounter::setFacilityLevel(C::Kind kind,int number,int next) {
    const int i=facilityIndex(kind,number);
    if (i>=0) changeLevel(facilities[i].level,facilities[i].health,next,BuildingLevels::maximum);
}

const SkeletonEncounter::Fighter* SkeletonEncounter::threatenedBuilding() const {
    const Fighter* urgent=nullptr;
    for (const auto& f:enemies) {
        if (!f.health || !f.raiding || f.victim || f.airborne || f.siegeTarget==-1) continue;
        const auto* site=f.siegeTarget>0 ? &walls.at(f.siegeTarget-1) :
                         f.siegeTarget<=-2 ? &friendlyTowers.at(-2-f.siegeTarget) :
                         f.raidSite>=0 ? &facilities.at(f.raidSite) : nullptr;
        if (site && site->health && (!urgent || site->health*urgent->maxHealth()<urgent->health*site->maxHealth()))
            urgent=site;
    }
    return urgent;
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
    if (const auto* site=facility(C::Infirmary); site && !site->health) {
        heroTreatment={};
        for (auto& ally:allies) ally.treatment={};
        return;
    }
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
        return f.health>0 && f.raiding && f.raidSite<0 && f.siegeTarget==0 && !f.victim && f.windup>0;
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
        f.raidSite=-1;
        if (f.airborne) f.position=f.home;
        f.airborne=f.raiding=false;
    }
}

namespace {
bool ranged(const SkeletonEncounter::Fighter& f) {
    return f.kind==C::Archer || f.kind==C::DarkMarshal || C::flying(f.kind);
}

bool heavy(const SkeletonEncounter::Fighter& f) {
    using L=TroopLook;
    return f.isGolem() || f.look==L::Rosenschild || f.look==L::Dorndrache ||
        f.look==L::Rammwidder || f.look==L::Koloss || f.look==L::Eisenmammut ||
        f.look==L::Wabenwall || f.look==L::Sturmqualle ||
        f.look==L::Taucherglocke || f.look==L::Schienenassel;
}
}

// A responding village sends a small detachment between scheduled waves.
// Retaliation belongs to the injured village, other opportunities go to
// the closest camp that can spare a patrol.
void SkeletonEncounter::trySortie(RaidCause cause,SDL_FPoint site,int rival) {
    if (!stronghold.isBuilding() || outcome!=Ending::None || !playerHealth || sortie.used ||
        announced.base || waveClock<=raidWarning+10 || (wave && waveClock>waveInterval()-20) || raiders()) return;
    const int limit=std::min(4,2+wave/4);
    int chosen=0;
    float nearest=std::numeric_limits<float>::max();
    for (int base:VillageRoster::rivals) {
        if (rival && rival!=base) continue;
        const auto group=raidParty(base,limit,false,true);
        if (group.empty()) continue;
        const float gap=distance(enemies[group.front()].home,site);
        if (gap>=nearest) continue;
        chosen=base;
        nearest=gap;
    }
    if (!chosen) return;
    announced={chosen,0,limit};
    sortie.cause=cause;
    if (cause==RaidCause::Expansion) {
        for (std::size_t i=0;i<facilities.size();++i) {
            const auto& mine=facilities[i];
            if (mine.kind==C::Mine && distance(mine.position,site)<1) sortie.mine=int(i);
        }
    }
    sortie.used=true;
    sortie.resume=std::max(60.f,waveClock-raidWarning);
    waveClock=raidWarning;
}

std::vector<std::size_t> SkeletonEncounter::raidParty(int base,int limit,bool fortified,bool regularsOnly) const {
    std::vector<std::size_t> party;
    if (!base || allied(base) || limit<=0) return party;
    bool hall=false;
    int garrison=0;
    for (std::size_t i=0;i<enemies.size();++i) {
        const auto& f=enemies[i];
        if (f.base!=base || f.health<=0 || f.raiding) continue;
        if (f.kind==C::Hall) hall=true;
        if (f.isBuilding() || distance(f.position,f.home)>175) continue;
        ++garrison;
        if (regularsOnly && f.isLeader()) continue;
        if (f.victim || f.windup>0 || f.strikeAnimation>0 || f.hitFlash>0 || 3*f.health<f.maxHealth()) continue;
        party.push_back(i);
    }
    if (!hall || party.empty()) return {};
    if (regularsOnly) {
        limit=std::min(limit,garrison-2);
        if (limit<2 || party.size()<2) return {};
    }
    if (!wave && !regularsOnly) {
        // Keep the opening scouting patrol and leave the leader at home.
        if (garrison>1) std::erase_if(party,[&](auto i){return enemies[i].isLeader();});
    } else {
        // Keep two posts manned in a full village and one in a depleted one.
        limit=std::min(limit,garrison>=5 ? garrison-2 : std::max(1,garrison-1));
        const auto strength=[&](const Fighter& f) {
            return 6*f.level+f.health+(heavy(f) ? (fortified ? 6 : 3) : 0)+(f.isGolem() && fortified ? 4 : 0);
        };
        std::stable_sort(party.begin(),party.end(),[&](auto i,auto j){
            return strength(enemies[i])>strength(enemies[j]);
        });
        // Pair the strongest fighter with a complementary escort.
        const auto escort=std::find_if(party.begin()+1,party.end(),[&](auto i){
            return ranged(enemies[i])!=ranged(enemies[party.front()]);
        });
        if (escort!=party.end()) std::rotate(party.begin()+1,escort,escort+1);
    }
    if (int(party.size())>limit) party.resize(limit);
    return party;
}

SkeletonEncounter::RaidPlan SkeletonEncounter::raidPlan() const {
    const int room=maxRaiders-raiders();
    if (room<=0 || !stronghold.health || outcome!=Ending::None) return {};
    const auto standing=[](const auto& sites) {
        return std::count_if(sites.begin(),sites.end(),[](const Fighter& f){return f.health>0;});
    };
    const auto towers=standing(friendlyTowers), barricades=standing(walls);
    const int pressure=(stronghold.level>=4 || towers>=2 || barricades>=4)
                      +(stronghold.level>=10 || towers>=4 || barricades>=10);
    const bool fortified=barricades || towers;
    RaidPlan plan;
    // Once warned, a defeated signatory can drop out but no third village can
    // take its place. Re-check the actual troops at departure, including truces.
    if (announced.base) {
        plan.orders=announced;
        plan.party=raidParty(announced.base,std::min(room,announced.limit),fortified,sortie.cause!=RaidCause::Regular);
        auto support=raidParty(announced.partner,std::min(room-int(plan.party.size()),announced.limit),fortified);
        if (plan.party.empty()) plan.orders.base=announced.partner;
        if (plan.party.empty() || support.empty()) plan.orders.partner=0;
        plan.party.insert(plan.party.end(),support.begin(),support.end());
        if (plan.party.empty()) return {};
        return plan;
    }
    const int limit=std::min({room,7,3+wave/4+(wave ? pressure : 0)});
    const auto& rivals=VillageRoster::rivals;
    for (std::size_t offset=0;offset<rivals.size();++offset) {
        const int base=rivals[(wave+offset)%rivals.size()];
        plan.party=raidParty(base,limit,fortified);
        if (plan.party.empty()) continue;
        plan.orders={base,0,limit};
        break;
    }
    // Alternate joint offensives with solo raids. Defences can bring the
    // first pact forward, but the first two waves always come from one camp.
    if (wave<2 || wave%2 || (wave<4 && !fortified && !pressure) || plan.party.size()<2) return plan;
    const auto approach=[&](const Fighter& f){
        const float d=std::max(1.f,distance(f.home,stronghold.position));
        return SDL_FPoint{(f.home.x-stronghold.position.x)/d,(f.home.y-stronghold.position.y)/d};
    };
    const auto axis=approach(enemies[plan.party.front()]);
    const int share=std::min(limit,room/2);
    if (share<2) return plan;
    float best=0;
    std::vector<std::size_t> support;
    for (int base:rivals) {
        if (base==plan.orders.base) continue;
        auto squad=raidParty(base,share,fortified);
        if (squad.size()<2) continue;
        // Prefer a second front over sending both squads down the same lane.
        const auto flank=approach(enemies[squad.front()]);
        float score=6*(1-axis.x*flank.x-axis.y*flank.y);
        for (auto i:squad) score+=enemies[i].level+(barricades ? enemies[i].siegeDamage() : 1);
        if (score<=best) continue;
        best=score;
        plan.orders.partner=base;
        support=std::move(squad);
    }
    if (!support.empty()) {
        plan.orders.limit=share;
        if (int(plan.party.size())>share) plan.party.resize(share);
        plan.party.insert(plan.party.end(),support.begin(),support.end());
    }
    return plan;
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
    if (const int i=facilityIndex(kind,index); i>=0) site=&facilities[i];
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
    for (auto& site:facilities) {
        site.hitFlash=std::max(0.f,site.hitFlash-elapsed);
        if (site.health>0) continue;
        // A village without builders must be able to recover its ore supply.
        // Builders can restore a ruin immediately and repair all remaining HP.
        site.cooldown=std::max(0.f,site.cooldown-elapsed);
        if (site.cooldown>0 || !safeToRebuild(site,foot,allies)) continue;
        site.health=1;
        terrain.addStructureFootprint(site.position,site.buildingHalfWidth);
    }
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
    // Only a sustained expedition counts. Casualties and a hero scouting
    // alone do not expose the village. Re-arm on the party's return.
    constexpr float villageRadius=640;
    const bool away=playerHealth>0 && distance(foot,stronghold.position)>villageRadius &&
        std::count_if(allies.begin(),allies.end(),[&](const Defender& d){
            return d.health>0 && distance(d.position,stronghold.position)>villageRadius;
        })>int(allies.size()/2);
    if (!away) sortie.away=0;
    else if (sortie.away<exposureTime) {
        sortie.away=std::min(exposureTime,sortie.away+elapsed);
        if (sortie.away==exposureTime) trySortie(RaidCause::Exposed,stronghold.position);
    }
    if (waveClock>raidWarning || (waveClock>0 && announced.base)) return;
    const auto plan=raidPlan();
    if (waveClock>0) {
        announced=plan.orders;
        if (plan.party.empty()) waveClock=raidWarning;
        return;
    }
    announced={};
    const int mine=sortie.mine;
    sortie.mine=-1;
    // A sortie neither consumes a scheduled wave nor speeds up progression.
    // Even a cancelled sortie must not silently switch to a different camp.
    if (sortie.cause!=RaidCause::Regular) {
        waveClock=sortie.resume;
        sortie.resume=0;
        sortie.cause=RaidCause::Regular;
        if (plan.party.empty()) return;
    } else if (plan.party.empty()) {
        waveClock=raidWarning;
        return;
    } else {
        sortie.used=false;
        ++wave;
        waveClock=waveInterval();
    }
    int saboteurs=mine>=0 ? 2 : 0;
    for (const auto i:plan.party) {
        auto& f=enemies[i];
        f.raidSite=saboteurs>0 ? mine : -1;
        if (saboteurs>0) --saboteurs;
        const bool distant=distance(f.home,stronghold.position)>4000;
        f.airborne=distant;
        if (distant && target && &enemies[*target]==&f) cancelTarget();
        f.raiding=true;
        f.retreating=false;
        f.marchTime=0;
    }
    sounds|=cue(Sound::Raid);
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
        f.raidSite=-1;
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
            if (parent[next]!=-1) continue;
            if (at==center ? !clearPath(terrain,p,pos(next),true) :
                !terrain.openStep(x0+at%side,y0+at/side,x0+next%side,y0+next/side,true)) continue;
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
        const int objective=f.raidSite;
        if (f.raidSite>=0 && !facilities[f.raidSite].health) f.raidSite=-1;
        // A pair can break off to raid an accessible building along the route.
        // Keep the objective through fights with defenders and tower attacks.
        if (f.raidSite<0 && distance(f.position,attackPoint(stronghold,f.position))>strikeRange) {
            float best=180;
            for (std::size_t i=0;i<facilities.size();++i) {
                const auto& site=facilities[i];
                if (!site.health) continue;
                const float d=distance(f.position,site.position);
                if (d>=best || !clearPath(terrain,f.position,attackPoint(site,f.position),true)) continue;
                if (std::count_if(enemies.begin(),enemies.end(),[&](const Fighter& other){
                    return other.raiding && other.health>0 && other.raidSite==int(i);
                })>=2) continue;
                best=d;
                f.raidSite=int(i);
            }
        }
        f.siegeTarget=0;
        // Breach the first segment blocking the approach. Ignore walls behind the attacker.
        const auto goal=attackPoint(f.raidSite<0 ? stronghold : facilities[f.raidSite],f.position);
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
            nearest=std::numeric_limits<float>::max();
            for (std::size_t i=0;i<friendlyTowers.size();++i) {
                const auto& tower=friendlyTowers[i];
                const float dx=tower.position.x-f.position.x,dy=tower.position.y-f.position.y;
                const float d=distance(tower.position,f.position);
                const float x=(goal.x-f.position.x)/gap,y=(goal.y-f.position.y)/gap;
                if (!tower.health || d>tower.towerRange() || d>=nearest || dx*x+dy*y<0 || dx*x+dy*y>gap ||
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
        if (previous!=f.siegeTarget || objective!=f.raidSite) f.marchTime=0;
    }
    auto& building=f.siegeTarget>0 ? walls.at(f.siegeTarget-1) :
                   f.siegeTarget<=-2 ? friendlyTowers.at(-2-f.siegeTarget) :
                   f.raidSite>=0 ? facilities.at(f.raidSite) : stronghold;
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
        building.cooldown=building.kind==C::Tower ? 0.f : 60.f;
        return false;
    }
    outcome=playerHealth>0 ? Ending::Escape : f.base==2 ? Ending::Awakening : Ending::Pardon;
    return true;
}

void SkeletonEncounter::writeBattle(std::ostream& out,const Player& hero,std::span<const Defender> allies) const {
    if (!stronghold.isBuilding()) return;
    const auto p=hero.getFootPosition();
    out<<"DEFENCE2 "<<wave<<' '<<waveClock<<' '<<stronghold.health<<' '<<int(outcome)<<' '
       <<playerHealth<<' '<<knockedOut<<' '<<p.x<<' '<<p.y;
    // Keep the tower and troop rows at fixed offsets during a warning or expedition.
    if (announced.base) out<<" RAID1 "<<announced.base<<' '<<announced.partner<<' '<<announced.limit;
    if (sortie.used || sortie.away>0)
        out<<" SORTIE1 "<<int(sortie.cause)<<' '<<sortie.resume<<' '<<sortie.away<<' '<<sortie.used;
    out<<'\n'<<friendlyTowers.size();
    for (const auto& t:friendlyTowers) out<<' '<<t.health;
    if (!facilities.empty()) {
        out<<" SITES1 "<<facilities.size();
        for (const auto& site:facilities) out<<' '<<site.health<<' '<<site.cooldown;
        out<<' '<<sortie.mine;
        for (std::size_t i=0;i<enemies.size();++i) {
            const auto& f=enemies[i];
            if (f.health>0 && f.raiding && f.raidSite>=0) out<<' '<<i<<' '<<f.raidSite;
        }
        out<<" -1";
    }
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
    auto& order=saved.announced;
    order={};
    if ((in>>std::ws).peek()=='R') {
        if (!(in>>tag>>order.base>>order.partner>>order.limit) || tag!="RAID1" ||
            saved.waveClock>raidWarning || order.base<1 || order.base>=VillageRoster::villageCount ||
            order.partner<0 || order.partner>=VillageRoster::villageCount || order.partner==order.base ||
            order.limit<1 || order.limit>(order.partner ? maxRaiders/2 : 7)) return false;
    }
    auto& response=saved.sortie;
    response={};
    if ((in>>std::ws).peek()=='S') {
        int cause;
        if (!(in>>tag>>cause>>response.resume>>response.away>>response.used) || tag!="SORTIE1" ||
            cause<0 || cause>int(RaidCause::Exposed) || !(response.away>=0 && response.away<=exposureTime)) return false;
        response.cause=static_cast<RaidCause>(cause);
        if (response.cause==RaidCause::Regular) {
            if (response.resume!=0) return false;
        } else if (!response.used || !order.base || order.partner || order.limit<2 || order.limit>4 ||
                   !(response.resume>=60 && response.resume<=150-raidWarning)) return false;
    }
    std::size_t count;
    if (!(in>>count) || count!=saved.friendlyTowers.size()) return false;
    for (auto& tower:saved.friendlyTowers)
        if (!(in>>tower.health) || tower.health<0 || tower.health>tower.maxHealth()) return false;
    for (auto& f:saved.enemies) f.raidSite=-1;
    if ((in>>std::ws).peek()=='S') {
        auto& sites=saved.facilities;
        if (!(in>>tag>>count) || tag!="SITES1" || count!=sites.size()) return false;
        for (auto& site:sites)
            if (!(in>>site.health>>site.cooldown) || site.health<0 || site.health>site.maxHealth() ||
                !(site.cooldown>=0 && site.cooldown<=60) || (site.health && site.cooldown)) return false;
        if (!(in>>response.mine) || response.mine< -1 || response.mine>=int(count)) return false;
        if (response.mine>=0 && (response.cause!=RaidCause::Expansion || sites[response.mine].kind!=C::Mine)) return false;
        for (;;) {
            int i,goal;
            if (!(in>>i)) return false;
            if (i==-1) break;
            if (i<0 || i>=int(saved.enemies.size()) || saved.enemies[i].raidSite>=0 ||
                !(in>>goal) || goal<0 || goal>=int(count)) return false;
            saved.enemies[i].raidSite=goal;
        }
    }
    for (auto& w:saved.walls)
        if (!(in>>w.health>>w.cooldown) || w.health<0 || w.health>w.maxHealth() ||
            !(w.cooldown>=0 && w.cooldown<=60)) return false;
    for (auto& a:units)
        if (!(in>>a.health>>a.position.x>>a.position.y) || a.health<0 || a.health>a.maxHealth || !valid(a.position)) return false;
    for (auto& f:saved.enemies) {
        if (!(in>>f.health>>f.position.x>>f.position.y>>f.raiding) || f.health<0 ||
            f.health>f.maxHealth() || !valid(f.position)) return false;
        if (f.isBuilding() && (distance(f.position,f.home)>0.01f || f.raiding)) return false;
        if (f.raidSite>=0 && (!f.raiding || !f.health)) return false;
        // The airborne leg ends at 1200, so its saved position is sufficient to resume it.
        f.airborne=f.raiding && distance(f.home,stronghold.position)>4000 &&
                   distance(f.position,stronghold.position)>1200;
    }
    saved.advanceCollapses(collapseDuration);
    *this=std::move(saved);
    std::copy(units.begin(),units.end(),allies.begin());
    for (const auto& t:friendlyTowers) if (!t.health) terrain.removeStructureFootprint(t.position);
    for (const auto& site:facilities) if (!site.health) terrain.removeStructureFootprint(site.position);
    for (const auto& w:walls) if (!w.health) terrain.removeStructureFootprint(w.position);
    for (const auto& f:enemies) if (f.isBuilding() && !f.health) terrain.removeStructureFootprint(f.home);
    if (!hero.setFootPosition(point)) hero.setFootPosition(playerSpawn);
    return true;
}
