#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/view/mine_rail.h"

namespace {
void requireRail(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Rail traffic: %s\n",message);
        std::exit(1);
    }
}
using Economy=VillageEconomy;
const std::array<Economy::Buildings,3> villages{{{true,true,true},{true,true,true},{true,true,true}}};

void checkSeparation(const Economy& economy, const MineRail& a, int i, const MineRail& b, int j) {
    if (economy.trackProgress(i)<1 || economy.trackProgress(j)<1 ||
        economy.traffic().hidden(i) || economy.traffic().hidden(j)) return;
    const auto p=a.pose(economy.cart(i)).point, q=b.pose(economy.cart(j)).point;
    requireRail(std::abs(p.x-q.x)>30 || std::abs(p.y-q.y)>25,"Loaded tubs must not overlap");
}
}

void checkRailTraffic(SDL_Renderer* renderer) {
    // All water has elevation zero. Supply surveyed lines directly for
    // controlled geometry, then repeat with the planner on actual grass.
    TileModel level({},+[](int,int){return Biome::SHALLOW_WATER;});
    const auto rail=[&](std::vector<SDL_FPoint> points) {
        MineRail result;
        requireRail(result.build(renderer,level,{std::move(points)}),"Build test line");
        return result;
    };
    const auto east=rail({{0,140},{280,140}});
    const auto south=rail({{140,0},{140,280}});
    const auto diagonal=rail({{20,20},{260,260}});
    const auto bypass=rail({{0,380},{280,380}});
    Economy convoy;
    for (auto line : {&east,&south,&diagonal}) convoy.appendRail(line->trafficPath());
    requireRail(convoy.traffic().junctions().size()==1 &&
                convoy.traffic().junctions()[0].branches.size()==3,"One switch for three intersecting tracks");
    auto largeStep=convoy;
    largeStep.update(48,villages);
    int stops=0, resumes=0;
    for (int tick=0;tick<48*128;++tick) {
        std::array<Economy::Cart,3> before;
        std::array<int,3> balances;
        std::array<bool,3> queued;
        for (int i=0;i<3;++i) {
            before[i]=convoy.cart(i);
            balances[i]=convoy.ore(i);
            queued[i]=convoy.traffic().waiting(i);
        }
        convoy.update(1.f/128,villages);
        for (int i=0;i<3;++i) {
            if (!queued[i]) continue;
            if (!convoy.traffic().waiting(i)) {
                ++resumes;
                continue;
            }
            ++stops;
            requireRail(!convoy.traffic().hidden(i) && before[i].position==convoy.cart(i).position &&
                        before[i].load==convoy.cart(i).load && balances[i]==convoy.ore(i),
                        "A waiting cart stands visibly still and cannot credit ore");
        }
        checkSeparation(convoy,east,0,south,1);
        checkSeparation(convoy,east,0,diagonal,2);
        checkSeparation(convoy,south,1,diagonal,2);
    }
    requireRail(stops>0 && resumes>5,"The right of way changes hands");
    for (int i=0;i<3;++i) {
        requireRail(convoy.ore(i)>30,"No starvation on a busy junction");
        requireRail(convoy.ore(i)==largeStep.ore(i) &&
                    std::abs(convoy.deliveryProgress(i)-largeStep.deliveryProgress(i))<0.0001f,
                    "No tunnelling or extra credits when a frame spans several journeys");
    }

    // One shared approach includes unloading and the empty return.
    const auto merge=rail({{130,0},{130,140},{280,140}});
    Economy depot;
    for (auto line : {&east,&merge,&bypass}) depot.appendRail(line->trafficPath());
    requireRail(depot.traffic().junctions().size()==1,"A common terminal spur gets one turnout");
    bool heldOnReturn=false;
    for (int tick=0;tick<32*128;++tick) {
        depot.update(1.f/128,villages);
        checkSeparation(depot,east,0,merge,1);
        for (int i=0;i<2;++i)
            heldOnReturn|=depot.traffic().waiting(i) && depot.cart(1-i).load==0 && depot.cart(1-i).position>0.65f;
    }
    requireRail(heldOnReturn && depot.ore(0)>12 && depot.ore(1)>12 && depot.ore(2)==78,
                "Empty carts clear the turnout before the next load, without blocking a bypass");
    const auto twice=rail({{60,0},{60,220},{220,220},{220,0}});
    Economy crossings;
    crossings.appendRail(east.trafficPath());
    crossings.appendRail(twice.trafficPath());
    requireRail(crossings.traffic().junctions().size()==2,"Two separate crossings between the same pair");
    for (int n=0;n<2000;++n) {
        crossings.update(.016f,villages);
        checkSeparation(crossings,east,0,twice,1);
    }
    requireRail(crossings.ore(0)>30 && crossings.ore(1)>30,"Successive switches release independently");
    // A third crossing extends an existing block while a cart is already
    // approaching. Its safe stopping point must remain visible.
    const auto main=rail({{0,140},{440,140}});
    const auto earlier=rail({{80,0},{80,280}});
    const auto later=rail({{180,50},{180,330}});
    const auto extension=rail({{130,0},{130,280}});
    Economy live;
    live.update(120,villages);
    live.update(0,{});
    for (auto line : {&main,&earlier,&later}) live.appendRail(line->trafficPath());
    live.update(.78f,villages);
    const auto stop=live.cart(0).position;
    requireRail(live.construct(StrategyCampaign::Mine,280),"Build during a crossing");
    live.appendRail(extension.trafficPath());
    live.update(0,villages);
    requireRail(live.traffic().waiting(0) && !live.traffic().hidden(0) && live.cart(0).position==stop &&
                !live.traffic().waiting(2) && !live.traffic().hidden(2),
                "Growing a block must not hide a safe waiting cart");
    for (int tick=0;tick<1500;++tick) {
        live.update(.01f,villages);
        checkSeparation(live,main,0,earlier,1);
        checkSeparation(live,main,0,later,2);
        checkSeparation(live,main,0,extension,3);
    }
    requireRail(live.ore(1)>12 && live.ore(2)>12,"Resume through the extended block");

    Economy shared;
    for (int i=0;i<2;++i) shared.appendRail(east.trafficPath());
    for (int tick=0;tick<3000;++tick) {
        shared.update(.01f,villages);
        checkSeparation(shared,east,0,east,1);
    }
    requireRail(shared.ore(0)>18 && shared.ore(1)>18,"A shared loading bay releases between trips");
    shared.disconnect(0);
    const int ore=shared.ore(1);
    shared.update(10,villages);
    requireRail(shared.ore(1)>=ore+18,"A disconnected rail releases its reservation");

    TileModel meadow({},+[](int,int){return Biome::GRASS;});
    const auto station=TileModel::tileToWorld(70,64);
    MineRail first,extra;
    requireRail(first.build(renderer,meadow,MineRoute::plan(meadow,{},TileModel::tileToWorld(64,64),station)),
                "Plan a starting track");
    const std::array existing{&first.alignment()};
    auto route=MineRoute::plan(meadow,{},TileModel::tileToWorld(60,68),station,existing);
    const float length=route.length;
    requireRail(extra.build(renderer,meadow,std::move(route)),"Plan a second line to the same barracks");
    const auto connect=[&](Economy& e) {
        e.appendRail(first.trafficPath());
        e.appendRail({});
        e.appendRail({});
        e.appendRail(extra.trafficPath());
        e.update(0,villages);
    };
    Economy town;
    town.update(24,villages);
    requireRail(town.construct(StrategyCampaign::Mine,length),"Pay for a second mine");
    connect(town);
    requireRail(!town.traffic().junctions().empty(),"Attach a switch at the common barracks");
    const auto end=first.trafficPath().track.back();
    const auto turnout=town.traffic().junctions().back().point;
    requireRail(std::hypot(turnout.x-end.x,turnout.y-end.y)>6,"Place the turnout outside the barracks door");
    const int balance=town.ore(0);
    bool restored=false;
    for (int tick=0;tick<6000;++tick) {
        town.update(.01f,villages);
        checkSeparation(town,first,0,extra,3);
        if (!restored && (town.traffic().waiting(0) || town.traffic().waiting(3))) {
            std::stringstream save;
            town.writeHome(save);
            Economy loaded;
            requireRail(loaded.readHome(save,std::array{length}),"Read a village while waiting");
            connect(loaded);
            requireRail(loaded.traffic().waiting(0)==town.traffic().waiting(0) &&
                        loaded.traffic().waiting(3)==town.traffic().waiting(3),"Rebuild clearance from saved clocks");
            town=std::move(loaded);
            restored=true;
        }
    }
    requireRail(restored && town.ore(0)>balance+90,"A rebuilt approach keeps delivering after reload");
}
