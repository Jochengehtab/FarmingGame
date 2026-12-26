#include "village_builders.h"
#include <cmath>
#include <istream>
#include <limits>
#include <ostream>
#include <queue>

namespace {
float gap(SDL_FPoint a,SDL_FPoint b) { return std::hypot(a.x-b.x,a.y-b.y); }
}

VillageBuilder::VillageBuilder(int slot, SDL_FPoint hut, bool redHelmet)
    : home{hut.x+(redHelmet?16.f:-16.f),hut.y+18},position(home),red(redHelmet),left(redHelmet),
      phase(redHelmet?.5f:0.f),hutSlot(slot) {}

SDL_FPoint VillageBuilder::stand(const SkeletonEncounter::Fighter& building) const {
    // Adjacent wall pieces can be only (32,16) apart. Work on the
    // accessible side without standing inside the neighbouring foundation.
    const bool wall=building.kind==StrategyCampaign::Wall;
    const float x=wall ? 10.f : 16.f;
    const float y=wall && position.y<building.position.y ? -16.f : 16.f;
    return {building.position.x+(red?x:-x),building.position.y+y};
}

void VillageBuilder::start(Motion next) {
    if (motion!=next) phase=0;
    motion=next;
}

bool VillageBuilder::plan(TileModel& terrain, SDL_FPoint goal) {
    const auto clear=[&](SDL_FPoint a,SDL_FPoint b) { return SkeletonEncounter::clearPath(terrain,a,b); };
    if (!clear(goal,goal)) return false;
    if (clear(position,goal)) {
        route={goal};
        return true;
    }
    // A village can span 2 x 640 units. Keep the search local and cache the
    // complete walk. Replan only after a foundation obstructs the next step.
    constexpr int radius=96, side=2*radius+1, center=radius*side+radius;
    // A ground order can take a builder well outside the village. Follow
    // the squad's land waypoints until the remaining walk fits the local grid.
    if (std::abs(goal.x-position.x)>16*radius || std::abs(goal.y-position.y)>16*radius) {
        const auto next=SkeletonEncounter::movementWaypoint(terrain,position,goal,false);
        if (gap(next,position)<.01f) return false;
        route={goal,next};
        return true;
    }
    const auto point=[&](int i) {
        return SDL_FPoint{position.x+16*(i%side-radius),position.y+16*(i/side-radius)};
    };
    using Entry=std::pair<float,int>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> open;
    std::vector<int> parent(side*side,-1);
    std::vector<float> cost(side*side,std::numeric_limits<float>::max());
    open.emplace(gap(position,goal),center);
    cost[center]=0;
    while (!open.empty()) {
        const auto [score,i]=open.top();
        open.pop();
        const auto p=point(i);
        const float distance=gap(p,goal);
        if (score>cost[i]+distance) continue;
        if (distance<36 && clear(p,goal)) {
            route={goal};
            for (int step=i;step!=center;step=parent[step])
                if (!clear(point(parent[step]),route.back())) route.push_back(point(step));
            return true;
        }
        if (i%side==0 || i%side==side-1 || i/side==0 || i/side==side-1) continue;
        for (int next : {i+1,i-1,i+side,i-side,i+side+1,i+side-1,i-side+1,i-side-1}) {
            const auto q=point(next);
            const float length=cost[i]+gap(p,q);
            if (cost[next]<=length || !clear(p,q)) continue;
            cost[next]=length;
            parent[next]=i;
            open.emplace(length+gap(q,goal),next);
        }
    }
    return false;
}

bool VillageBuilder::moveTo(SDL_FPoint goal,TileModel& terrain) {
    if (!plan(terrain,goal)) return false;
    target=treeId=-1;
    start(Walking);
    return true;
}

bool VillageBuilder::fell(int id,TileModel& terrain) {
    const auto tree=terrain.tree(id);
    if (!tree) return false;
    // The axe reaches the trunk from either side. Keep the two workers apart.
    const float side=red?18.f:-18.f;
    for (float dx:{side,-side}) {
        const SDL_FPoint place{tree->foot.x+dx,tree->foot.y};
        if (!SkeletonEncounter::clearPath(terrain,place,tree->foot) || !moveTo(place,terrain)) continue;
        treeId=id;
        return true;
    }
    return false;
}

bool VillageBuilder::assign(int slot,const VillageUpgrades& village,TileModel& terrain) {
    const auto* site=village.defence(slot);
    if (!site || site->health>=site->maxHealth() || !moveTo(stand(*site),terrain)) return false;
    target=slot;
    return true;
}

VillageBuilder::Result VillageBuilder::update(float dt,const VillageUpgrades& village,SkeletonEncounter& battle,
        TileModel& terrain,SDL_FPoint hero,std::span<const SkeletonEncounter::Defender> allies) {
    toolContact=false;
    const auto* site=village.defence(target);
    if (treeId>=0 && terrain.felled(treeId)) {
        treeId=-1;
        route.clear();
        start(Idle);
    }
    if (!terrain.canOccupy(position)) {
        // A breached wall may rebuild under a walking or parked worker.
        // Leave the foundation on the nearest free side before replanning.
        for (float dy : {-8.f,8.f,-16.f,16.f,-24.f,24.f}) {
            const SDL_FPoint outside{position.x,position.y+dy};
            if (!terrain.canOccupy(outside) || terrain.isWaterAt(outside) ||
                terrain.crossesLedge(position,outside)) continue;
            position=outside;
            break;
        }
    }
    if (site && site->health==site->maxHealth()) {
        target=-1;
        start(Walking);
        if (!plan(terrain,home)) {
            route.clear();
            start(Idle);
            return Obstructed;
        }
        return Completed;
    }
    if (!route.empty()) {
        if (!SkeletonEncounter::clearPath(terrain,position,route.back()) &&
            !plan(terrain,site?stand(*site):route.front())) {
            target=treeId=-1;
            route.clear();
            start(Idle);
            return Obstructed;
        }
        const auto next=route.back();
        const float length=gap(position,next),step=std::min(length,dt*42);
        if (next.x!=position.x) left=next.x<position.x;
        phase=std::fmod(phase+step/36,1.f);
        if (length>step) {
            position={std::lerp(position.x,next.x,step/length),std::lerp(position.y,next.y,step/length)};
            return Busy;
        }
        position=next;
        route.pop_back();
        if (!route.empty()) return Busy;
    }
    const auto tree=treeId>=0 ? terrain.tree(treeId) : std::nullopt;
    if (!site && !tree) {
        treeId=-1;
        if (gap(position,home)<.01f) left=red;
        start(Idle);
        phase=std::fmod(phase+dt/1.76f,1.f);
        return Busy;
    }
    left=tree ? position.x>tree->foot.x : red;
    start(tree ? Chopping : Hammering);
    const int level=village.level({VillageUpgrades::Village,hutSlot});
    const float prior=phase;
    const float progress=phase+dt*(1+.1f*(level-1))/1.12f;
    phase=std::fmod(progress,1.f);
    // Both tools make contact on frame five.
    constexpr float contact=5.f/8;
    toolContact=std::floor(progress-contact)>std::floor(prior-contact);
    if (!toolContact) return Busy;
    if (tree) {
        if (terrain.chop(treeId)) {
            treeId=-1;
            start(Idle);
            return Felled;
        }
    } else if (!battle.repair(site->kind,village.defenceIndex(target),terrain,hero,allies)) return Unsafe;
    return Busy;
}

std::optional<SDL_FPoint> VillageBuilder::lampTarget(const VillageUpgrades& village,TileModel& terrain) const {
    if (motion==Walking && !route.empty()) {
        // Follow the current leg, not the destination beyond a bend or a wall.
        const auto next=route.back();
        const float distance=gap(position,next);
        if (distance<=48) return next;
        return SDL_FPoint{std::lerp(position.x,next.x,48/distance),std::lerp(position.y,next.y,48/distance)};
    }
    if (motion==Hammering) {
        if (const auto* site=village.defence(target)) return site->position;
    }
    if (motion==Chopping && treeId>=0) {
        if (const auto tree=terrain.tree(treeId)) return tree->foot;
    }
    return std::nullopt;
}

void VillageBuilder::write(std::ostream& out) const {
    const auto goal=route.empty()?position:route.front();
    out<<position.x<<' '<<position.y<<' '<<target<<' '<<phase<<' '<<goal.x<<' '<<goal.y<<' '<<treeId<<'\n';
}

bool VillageBuilder::read(std::istream& in,const VillageUpgrades& village,TileModel& terrain,bool legacy,int version) {
    SDL_FPoint p,goal=home;
    int slot;
    float time;
    const auto inWorld=[](SDL_FPoint point) {
        const auto tile=TileModel::worldToTile(point.x,point.y);
        return tile.x>=-.5f && tile.y>=-.5f && tile.x<TILE_SIZE-.5f && tile.y<TILE_SIZE-.5f;
    };
    if (!(in>>p.x>>p.y>>slot>>time) || !(time>=0 && time<=1) || !inWorld(p)) return false;
    if (version>=2 && (!(in>>goal.x>>goal.y) || !inWorld(goal))) return false;
    int savedTree=-1;
    if (version>=3 && (!(in>>savedTree) || savedTree<-1 || savedTree>=TILE_SIZE*TILE_SIZE ||
                       (savedTree>=0 && slot!=-1))) return false;
    if (legacy && slot>=StrategyCampaign::Depot && slot<village.count(VillageUpgrades::Village)) ++slot;
    if (slot!=-1 && !village.defence(slot)) return false;
    const auto* site=village.defence(slot);
    position=terrain.canOccupy(p) && !terrain.isWaterAt(p) ? p : home;
    route.clear();
    target=treeId=-1;
    start(Idle);
    if (savedTree>=0) {
        if (fell(savedTree,terrain) && gap(position,route.front())<.01f) start(Chopping);
    } else if (site && site->health<site->maxHealth()) {
        if (assign(slot,village,terrain) && gap(position,stand(*site))<.01f) start(Hammering);
    } else {
        if (site) goal=home;
        if (gap(position,goal)>.01f) moveTo(goal,terrain);
    }
    phase=time==1 ? 0 : time;
    return true;
}
