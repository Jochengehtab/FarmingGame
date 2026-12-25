#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <map>
#include <set>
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
    requireRail(convoy.traffic().conflicts()==3,"Reserve every pair on a raw three-line crossing");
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
    requireRail(depot.traffic().conflicts()==1,"A common terminal spur gets one block");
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
    requireRail(crossings.traffic().conflicts()==2,"Two separate crossings between the same pair");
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
    // Even when several mines approach the barracks from the same
    // direction, a physical turnout has exactly three distinct neighbours.
    using Node=std::pair<int,int>;
    std::map<Node,std::set<Node>> neighbours;
    const auto node=[](SDL_FPoint p){return Node{int(p.x),int(p.y)};};
    std::array<MineRoute,8> district;
    std::vector<const MineRoute*> previous;
    const SDL_FPoint terminus{0,2048};
    for (SDL_FPoint foot : {SDL_FPoint{-288,2048},{-192,2240},{144,2240},{-416,2176},
                            {192,1888},{-352,1888},{-64,2304},{320,2112}}) {
        auto& next=district[previous.size()];
        next=MineRoute::plan(meadow,{},foot,terminus,previous);
        requireRail(!next.nodes.empty(),"Connect each of eight mines to the common network");
        if (!previous.empty()) {
            requireRail(next.turnout>=2 && next.parentLine<previous.size(),"Attach to a previous route");
            const auto& parent=previous[next.parentLine]->nodes;
            const auto shared=next.nodes.size()-next.turnout;
            requireRail(shared>=3 && shared<=parent.size(),"Leave a shared exit clear of the door");
            for (std::size_t n=1;n<=shared;++n)
                requireRail(node(parent[parent.size()-n])==node(next.nodes[next.nodes.size()-n]),
                            "Follow exactly the same surveyed centerline after the switch");
            for (const auto* other : previous) if (other->turnout>=0) {
                const auto a=next.nodes[next.turnout],b=other->nodes[other->turnout];
                requireRail(std::hypot(a.x-b.x,a.y-b.y)>=42,"Separate consecutive switches");
            }
        }
        for (std::size_t i=1;i<next.nodes.size();++i) {
            const auto a=node(next.nodes[i-1]),b=node(next.nodes[i]);
            neighbours[a].insert(b);
            neighbours[b].insert(a);
        }
        previous.push_back(&next);
    }
    int forks=0;
    for (const auto& entry : neighbours) {
        requireRail(entry.second.size()<=3,"No fourth arm on a switch");
        forks+=entry.second.size()==3;
    }
    requireRail(forks==7,"Seven separate three-way turnouts for eight mines");

    Economy works;
    works.update(120,villages);
    requireRail(works.construct(StrategyCampaign::Mine,576) && works.construct(StrategyCampaign::Mine,96),
                "Plan a short branch while the trunk is under construction");
    for (int i=0;i<3;++i) works.appendRail({});
    works.appendRail(east.trafficPath());
    auto shortLine=south.trafficPath();
    shortLine.parentLine=3;
    shortLine.turnout=70;
    works.appendRail(std::move(shortLine));
    works.update(4,villages);
    requireRail(works.trackProgress(4)==1 && works.deliveryProgress(4)==0,"Wait until the trunk is ready");
    const auto laid=works.trackProgress(3);
    works.realign(3,480);
    requireRail(works.trackProgress(3)==laid,"Keep construction progress when migrating an old route");
    works.update(2,villages);
    requireRail(works.deliveryProgress(4)>0,"Dispatch when the trunk reaches the barracks");
    const auto trip=works.deliveryProgress(4);
    works.realign(4,384);
    requireRail(works.deliveryProgress(4)==trip,"Keep the delivery phase when rerouting");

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
