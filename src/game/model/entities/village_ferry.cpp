#include "skeleton_encounter.h"
#include "game/model/tile_model.h"
#include "game/model/village_upgrades.h"
#include <istream>
#include <ostream>

using C=StrategyCampaign;

void SkeletonEncounter::refreshPiers(TileModel& terrain) {
    std::array<bool,VillageRoster::villageCount> seen{};
    for (const auto& building:enemies) {
        if (building.kind!=C::Boathouse || !building.isBuilding()) continue;
        const int base=building.base;
        auto& ship=fleet[seen[base] ? forwardPort(base) : base];
        seen[base]=true;
        ship.base=base;
        if (ship.pier.walkway.empty()) {
            const auto pier=WaterRoute::berth(terrain,building.home);
            if (!pier) continue;
            ship.pier=*pier;
        }
        ship.level=building.level;
        ship.active=building.health>0;
    }
}

const SkeletonEncounter::Ferry* SkeletonEncounter::transport(const Fighter& f) const {
    if (!f.raiding) return nullptr;
    for (int slot:{f.base,forwardPort(f.base)}) {
        const auto& ship=fleet[slot];
        if (std::find(ship.crew.begin(),ship.crew.end(),std::size_t(&f-enemies.data()))!=ship.crew.end()) return &ship;
    }
    return nullptr;
}

std::optional<SDL_FPoint> SkeletonEncounter::forwardRequest(int base) const {
    for (const auto& f:enemies)
        if (f.base==base && f.health && f.raiding && f.shoreWait>0 && !f.sailing) return f.position;
    return {};
}

void SkeletonEncounter::updateFleet(float elapsed,TileModel& terrain) {
    for (int base:VillageRoster::rivals) {
        auto& ship=fleet[forwardPort(base)];
        if (!ship.active || ship.phase!=Ferry::Docked) continue;
        const auto post=forwardRequest(base);
        if (!post || distance(*post,ship.pier.shore)>720) continue;
        for (std::size_t i=0;i<enemies.size();++i) {
            auto& f=enemies[i];
            if (f.base!=base || !f.health || !f.raiding || f.shoreWait<0 || f.victim || f.windup ||
                f.strikeAnimation || transport(f) || distance(f.position,*post)>400) continue;
            f.shoreWait=-1;
            f.route={};
            ship.crew.push_back(i);
            ship.phase=Ferry::Planning;
        }
    }
    for (auto& ship:fleet) {
        if (ship.phase==Ferry::Docked) continue;
        const auto reset=[&] {
            ship.phase=Ferry::Docked;
            ship.crew.clear();
            ship.planner={};
            ship.trip={};
            ship.progress=ship.wait=0;
        };
        auto& crew=ship.crew;
        if (!ship.atSea()) {
            std::erase_if(crew,[&](auto i){return !enemies[i].health || !enemies[i].raiding;});
            if (!ship.active || crew.empty()) {
                reset();
                continue;
            }
        }
        if (ship.phase==Ferry::Planning) {
            const auto& leader=enemies[crew.front()];
            const auto& objective=leader.raidSite<0 ? stronghold : facilities[leader.raidSite];
            int budget=512;
            if (!ship.planner.planRaid(terrain,leader.position,attackPoint(objective,leader.position),
                                      budget,ship.pier,ship.trip)) continue;
            ship.planner={};
            if (ship.trip.channel.empty()) {
                reset(); // Walking wins, or there is no useful landing on this waterway.
                continue;
            }
            ship.phase=Ferry::Boarding;
        }
        if (ship.phase==Ferry::Boarding) {
            const auto ready=[&](auto index) {
                const auto& f=enemies[index];
                return !f.windup && !f.strikeAnimation && !f.victim && distance(f.position,ship.pier.shore)<=55 &&
                       WaterRoute::canBoard(terrain,ship.pier.shore,f.position);
            };
            // Wait briefly for stragglers, never pick them up from across a channel.
            if (!std::any_of(crew.begin(),crew.end(),ready)) continue;
            ship.wait+=elapsed;
            if (ship.wait<8 && !std::all_of(crew.begin(),crew.end(),ready)) continue;
            std::erase_if(crew,[&](auto i) {
                if (ready(i)) return false;
                auto& f=enemies[i];
                f.raiding=false;
                f.siegeTarget=f.raidSite=-1;
                f.route={};
                return true;
            });
            for (auto i:crew) {
                auto& f=enemies[i];
                if (target==i) cancelTarget();
                f.sailing=true;
                f.walking=false;
                f.route={};
                f.siegeTarget=-1;
            }
            ship.wait=0;
            ship.phase=Ferry::Outbound;
        }
        if (allied(ship.base)) ship.phase=Ferry::Returning;
        const bool returning=ship.phase==Ferry::Returning;
        const float speed=float(VillageUpgrades::sailingSpeed(ship.level));
        // A narrow river can have the launch and the arrival on one tile.
        const float length=std::hypot(TILE_WIDTH*.5f,TILE_HEIGHT*.5f)*(ship.trip.channel.size()-1);
        const float step=elapsed/std::max(.8f,length/speed);
        ship.progress=std::clamp(ship.progress+(returning ? -step : step),0.f,1.f);
        for (auto i:crew) enemies[i].position=ship.position();
        if (returning ? ship.progress>0 : ship.progress<1) continue;

        // A truce or a blocked landing brings the passengers back. Losing
        // the boathouse at sea prevents new launches, not a safe landing.
        if (!crew.empty()) {
            WaterRoute beach;
            beach.landing={returning ? ship.pier.shore : ship.trip.landing.front()};
            if (!beach.land(terrain,crew.size())) {
                ship.phase=Ferry::Returning;
                continue;
            }
            for (std::size_t n=0;n<crew.size();++n) {
                auto& f=enemies[crew[n]];
                f.position=beach.landing[n];
                f.sailing=false;
                f.route={};
                if (returning) f.raiding=false;
            }
            crew.clear();
        }
        if (returning || !ship.active) reset();
        else ship.phase=Ferry::Returning;
    }
}

// A passenger list, not the biome under a fighter, owns the travel mode.
// Keep the exact water path so reloading cannot switch rivers or spawn a hull.
void SkeletonEncounter::writeFleet(std::ostream& out) const {
    for (std::size_t slot=0;slot<fleet.size();++slot) {
        const auto& ship=fleet[slot];
        if (ship.phase==Ferry::Docked) continue;
        out<<"NAVY1 "<<slot<<' '<<int(ship.phase)<<' '<<ship.progress<<' '<<ship.wait<<' '<<ship.crew.size();
        for (auto index:ship.crew) out<<' '<<index;
        out<<' '<<ship.trip.channel.size();
        const auto writeTile=[&](SDL_FPoint p) {
            const auto t=TileModel::worldToTile(p.x,p.y);
            out<<' '<<std::lround(t.x)<<' '<<std::lround(t.y);
        };
        for (auto p:ship.trip.channel) writeTile(p);
        if (!ship.trip.channel.empty()) writeTile(ship.trip.landing.front());
        out<<'\n';
    }
}

bool SkeletonEncounter::readFleet(std::istream& in,TileModel& terrain) {
    fleet={};
    refreshPiers(terrain);
    bool hasVoyage=false;
    while ((in>>std::ws).peek()=='N') {
        hasVoyage=true;
        std::string tag;
        int slot,phase;
        std::size_t count;
        if (!(in>>tag>>slot>>phase) || tag!="NAVY1" || slot<=0 || slot>=int(fleet.size()) ||
            phase<Ferry::Planning || phase>Ferry::Returning) return false;
        auto& ship=fleet[slot];
        if (ship.phase!=Ferry::Docked || ship.pier.walkway.empty()) return false;
        ship.phase=Ferry::Phase(phase);
        if (!(in>>ship.progress>>ship.wait>>count) || !(ship.progress>=0 && ship.progress<=1) ||
            (!ship.atSea() && ship.progress) || !(ship.wait>=0 && ship.wait<=8.25f) ||
            count>maxRaiders || (!count && ship.phase!=Ferry::Returning)) return false;
        for (std::size_t n=0;n<count;++n) {
            std::size_t i;
            if (!(in>>i) || i>=enemies.size() || std::find(ship.crew.begin(),ship.crew.end(),i)!=ship.crew.end())
                return false;
            auto& f=enemies[i];
            if (f.base!=ship.base || f.isBuilding() || transport(f) || (ship.atSea() && !f.health)) return false;
            if (slot==forwardPort(f.base)) f.shoreWait=-1;
            ship.crew.push_back(i);
            f.sailing=ship.atSea();
        }
        if (!(in>>count) || count>65536 || (ship.phase==Ferry::Planning ? count!=0 : count==0)) return false;
        if (!count) continue;
        Point prev{};
        for (std::size_t i=0;i<=count;++i) {
            Point t;
            if (!(in>>t.x>>t.y) || t.x<0 || t.y<0 || t.x>=TILE_SIZE || t.y>=TILE_SIZE ||
                (i && std::abs(t.x-prev.x)+std::abs(t.y-prev.y)!=1)) return false;
            const auto p=TileModel::tileToWorld(t.x,t.y);
            if ((!i && distance(p,ship.pier.water)>1) || terrain.isWaterAt(p)!=(i<count)) return false;
            (i==count ? ship.trip.landing : ship.trip.channel).push_back(p);
            prev=t;
        }
        if (ship.atSea()) for (auto index:ship.crew)
            if (distance(enemies[index].position,ship.position())>1) return false;
    }
    for (auto& f:enemies) {
        if (f.isBuilding() || !f.health || f.sailing || !terrain.isWaterAt(f.position)) continue;
        // A pre-fleet save could put a lone guard in a river. Keep the
        // village intact and recall the orphan instead of inventing a ship.
        if (hasVoyage || terrain.isWaterAt(f.home)) return false;
        f.position=f.home;
        f.raiding=false;
        f.raidSite=f.siegeTarget=-1;
    }
    return true;
}
