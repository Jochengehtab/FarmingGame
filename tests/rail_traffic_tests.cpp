#include <array>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <map>
#include <set>
#include "game/view/mine_rail.h"
#include "game/model/trade_road.h"

namespace {
void requireRail(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr,"Rail traffic: %s\n",message);
        std::exit(1);
    }
}
using Economy=VillageEconomy;
const std::array<Economy::Buildings,VillageRoster::villageCount> villages{{{true,true,true,true},{true,true,true,true},{true,true,true,true}}};

// Credits no longer prove that the carts themselves can clear a junction.
struct Trips {
    std::array<int,3> arrivals{};
    void advance(Economy& economy, float elapsed) {
        const std::array load{economy.cart(0).load,economy.cart(1).load,economy.cart(2).load};
        economy.update(elapsed,villages);
        for (int i=0;i<3;++i)
            if (load[i]==1 && economy.cart(i).load<1) ++arrivals[i];
    }
};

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
    {
        Economy test;
        requireRail(!test.update(0,villages) && !test.update(2.35f,villages),"No unloading before arrival");
        requireRail(test.update(.06f,villages) && !test.update(.01f,villages),"Signal a physical unloading only once");
        test.disconnect(0);
        requireRail(!test.update(7,villages),"Distant enemy carts do not trigger home depot sounds");
    }
    {
        // A crossing follows the ground path, not a visual overlap on a hillside.
        TradeRoad road;
        road.path.points={{140,92},{140,140},{140,268}};
        road.measure();
        std::vector<RailCrossing> gates;
        east.crossings(gates,0,road,0);
        requireRail(gates.size()==1 && gates[0].distance==48 && gates[0].point.x==140 &&
                    gates[0].point.y==140 && gates[0].passages.size()==1,
                    "A crossing at two segment ends produces exactly one gate");
        east.crossings(gates,0,road,1);
        requireRail(gates.size()==1 && gates[0].passages.size()==2,"Shared trunk uses one signal for both lines");
        gates[0].passages.pop_back();
        TradeRoad tangent;
        tangent.path.points={{100,120},{140,140},{180,120}};
        tangent.measure();
        east.crossings(gates,1,tangent,0);
        tangent.path.points={{40,140},{200,140}};
        tangent.measure();
        east.crossings(gates,2,tangent,0);
        requireRail(gates.size()==1,"Touching and parallel paths do not add gates");
        std::vector<RailCrossing::Sample> high;
        for (int x=0;x<=560;++x) high.push_back({{x*.5f,140},310});
        RailCrossing::survey(gates,1,road,0,high,40);
        requireRail(gates.size()==1,"Separate elevations cannot create a phantom crossing");
        Economy underway;
        underway.connectTrader(0,176);
        underway.update(float(Economy::deliverySeconds*.55),villages);
        underway.setCrossings(gates);
        requireRail(underway.railCrossings()[0].barrier.closed(),"Restore a cart mid-crossing with the arm down");
        Economy crossing;
        crossing.appendRail(east.trafficPath());
        crossing.appendRail(bypass.trafficPath());
        crossing.appendRail(rail({{140,300},{140,460}}).trafficPath());
        requireRail(crossing.traffic().shared(),"A separate junction forces end-of-step signal checks");
        crossing.connectTrader(0,176);
        crossing.setCrossings(gates);
        int paused=0, held=0;
        int flashes=0, down=0, up=0, cycles=0;
        using Barrier=RailCrossing::Barrier;
        const auto& trader=crossing.trade().merchant(0);
        for (int tick=0;tick<60*105;++tick) {
            const auto old=trader.distance();
            const auto cart=crossing.cart(0).position;
            const auto prior=crossing.railCrossings()[0].barrier;
            crossing.update(1.f/60,villages);
            const auto& arm=crossing.railCrossings()[0].barrier;
            if (arm.warning() && arm.elapsed<Barrier::preflash) {
                ++flashes;
                requireRail(arm.position==0,"Warn with the arm upright before lowering");
            }
            if (arm.position>prior.position) ++down;
            if (arm.position<prior.position) ++up;
            requireRail(std::abs(arm.position-prior.position)<.03f,"No abrupt jumps when raising or lowering");
            if (prior.warning() && !arm.warning()) {
                requireRail(flashes>=13 && down>=40 && up>=35,"Show a complete warning, descent and lift");
                flashes=down=up=0;
                ++cycles;
            }
            if (crossing.traderWaiting(0)) {
                ++paused;
                requireRail(old==trader.distance() && crossing.railCrossings()[0].barrier.warning(),
                            "Signal stops a trader before the deck without losing the load");
            }
            const float now=crossing.cart(0).position;
            if (std::abs(now-.5f)*240<18) requireRail(arm.closed(),"Arm is down for both cart directions");
            if (now==cart && now>.1f && now<.9f) ++held;
            requireRail(std::abs(now-.5f)*240>13 || std::abs(trader.distance()-48)>16,
                        "No simultaneous cart and merchant on the crossing");
        }
        requireRail(cycles>2,"Repeated cart visits reopen the crossing");
        requireRail(paused && held && trader.deliveries==6 && crossing.trade().goods(0)==24,
                    "Both sides can yield and every paid delivery arrives once");
        requireRail(crossing.ore(0)+6*6==crossing.ore(1),"Gate delays do not change mine production");
        const auto parallel=rail({{0,174},{280,174}});
        parallel.crossings(gates,0,road,1);
        Economy pair;
        pair.connectTrader(0,176);
        pair.setCrossings(gates);
        requireRail(pair.railCrossings().size()==2 &&
                    pair.railCrossings()[0].exit==pair.railCrossings()[1].exit &&
                    pair.railCrossings()[0].entry==pair.railCrossings()[1].entry,
                    "No waiting area between closely spaced tracks");
        for (int tick=0;tick<600;++tick) {
            pair.update(1.f/60,villages);
            const auto& a=pair.railCrossings()[0].barrier;
            const auto& b=pair.railCrossings()[1].barrier;
            requireRail(a.position==b.position && a.elapsed==b.elapsed,"Adjacent gates move and blink together");
        }
        const auto before=pair.railCrossings()[0].barrier;
        pair.setCrossings(gates);
        requireRail(pair.railCrossings()[0].barrier.position==before.position &&
                    pair.railCrossings()[1].barrier.elapsed==before.elapsed,"Resurvey preserves the animation phase");
        pair.update(90,villages);
        requireRail(pair.trade().merchant(0).deliveries==6 && pair.ore(0)+36==pair.ore(2),
                    "Batched time clears both gates and preserves ore production");
        crossing.resetRails();
        requireRail(crossing.railCrossings().empty() && !crossing.traderWaiting(0),
                    "Removing a line releases its crossing");
    }
    Economy convoy;
    for (auto line : {&east,&south,&diagonal}) convoy.appendRail(line->trafficPath());
    requireRail(convoy.traffic().conflicts()==3,"Reserve every pair on a raw three-line crossing");
    auto largeStep=convoy;
    largeStep.update(48,villages);
    Economy clear;
    Trips convoyTrips;
    int stops=0, resumes=0, creditsAtStop=0;
    for (int tick=0;tick<48*128;++tick) {
        std::array<Economy::Cart,3> before;
        std::array<int,3> balances;
        std::array<bool,3> queued;
        for (int i=0;i<3;++i) {
            before[i]=convoy.cart(i);
            balances[i]=convoy.ore(i);
            queued[i]=convoy.traffic().waiting(i);
        }
        convoyTrips.advance(convoy,1.f/128);
        clear.update(1.f/128,villages);
        for (int i=0;i<3;++i) {
            requireRail(convoy.ore(i)==clear.ore(i) &&
                        std::abs(convoy.deliveryProgress(i)-clear.deliveryProgress(i))<0.0001f,
                        "A busy junction keeps the same credit schedule as a clear track");
            if (!queued[i]) continue;
            if (!convoy.traffic().waiting(i)) {
                ++resumes;
                continue;
            }
            ++stops;
            requireRail(!convoy.traffic().hidden(i) && before[i].position==convoy.cart(i).position &&
                        before[i].load==convoy.cart(i).load,"A waiting cart stands visibly still");
            if (balances[i]!=convoy.ore(i)) ++creditsAtStop;
        }
        checkSeparation(convoy,east,0,south,1);
        checkSeparation(convoy,east,0,diagonal,2);
        checkSeparation(convoy,south,1,diagonal,2);
    }
    requireRail(stops>0 && resumes>5,"The right of way changes hands");
    requireRail(creditsAtStop>0,"A batch can be credited during a stop");
    for (int i=0;i<3;++i) {
        requireRail(convoyTrips.arrivals[i]>5,"No starvation on a busy junction");
        requireRail(convoy.ore(i)==120 && convoy.ore(i)==largeStep.ore(i) &&
                    std::abs(convoy.cart(i).position-largeStep.cart(i).position)<0.0001f &&
                    std::abs(convoy.cart(i).load-largeStep.cart(i).load)<0.0001f &&
                    std::abs(convoy.deliveryProgress(i)-largeStep.deliveryProgress(i))<0.0001f,
                    "No tunnelling or extra credits when a frame spans several journeys");
    }

    // One shared approach includes unloading and the empty return.
    const auto merge=rail({{130,0},{130,140},{280,140}});
    Economy depot;
    for (auto line : {&east,&merge,&bypass}) depot.appendRail(line->trafficPath());
    requireRail(depot.traffic().conflicts()==1,"A common terminal spur gets one block");
    auto quick=depot;
    quick.setDepotLevel(0,20);
    auto standard=depot;
    quick.update(3.35f,villages);
    standard.update(3.35f,villages);
    requireRail(quick.cart(1).position>0 && standard.traffic().waiting(1),
                "A faster lift clears the common approach for the next mine sooner");
    Trips approachTrips;
    auto longFrame=depot;
    longFrame.update(32,villages);
    bool heldOnReturn=false;
    std::array<bool,2> loadedWhileWaiting{};
    for (int tick=0;tick<32*128;++tick) {
        const std::array before{depot.cart(0),depot.cart(1)};
        approachTrips.advance(depot,1.f/128);
        checkSeparation(depot,east,0,merge,1);
        for (int i=0;i<2;++i) {
            const auto cart=depot.cart(i);
            if (cart.position>0 && cart.position<1 && cart.load>0)
                requireRail(cart.load==1,"Dispatch only full carts");
            if (!depot.traffic().waiting(i)) continue;
            requireRail(cart.position==0 && !depot.traffic().hidden(i),"Queue visibly at the mine before the turnout");
            loadedWhileWaiting[i]|=before[i].position==0 && cart.load>before[i].load;
            heldOnReturn|=depot.cart(1-i).load==0 && depot.cart(1-i).position>0.65f;
        }
    }
    for (int i=0;i<2;++i)
        requireRail(loadedWhileWaiting[i] && std::abs(longFrame.cart(i).position-depot.cart(i).position)<.0001f &&
                    std::abs(longFrame.cart(i).load-depot.cart(i).load)<.0001f,
                    "Loading during a wait is independent of the frame rate");
    requireRail(heldOnReturn && approachTrips.arrivals[0]>2 && approachTrips.arrivals[1]>2 &&
                depot.ore(0)==78 && depot.ore(1)==78 && depot.ore(2)==78,
                "Empty carts clear the turnout before the next load, without blocking a bypass");
    const auto twice=rail({{60,0},{60,220},{220,220},{220,0}});
    Economy crossings;
    Trips crossingTrips;
    crossings.appendRail(east.trafficPath());
    crossings.appendRail(twice.trafficPath());
    requireRail(crossings.traffic().conflicts()==2,"Two separate crossings between the same pair");
    for (int n=0;n<2000;++n) {
        crossingTrips.advance(crossings,.016f);
        checkSeparation(crossings,east,0,twice,1);
    }
    requireRail(crossingTrips.arrivals[0]>5 && crossingTrips.arrivals[1]>5,"Successive switches release independently");
    // A third crossing extends an existing block while a cart is already
    // approaching. Its safe stopping point must remain visible.
    const auto main=rail({{0,140},{440,140}});
    const auto earlier=rail({{80,0},{80,280}});
    const auto later=rail({{180,50},{180,330}});
    const auto extension=rail({{130,0},{130,280}});
    Economy live;
    Trips liveTrips;
    live.update(120,villages);
    live.update(0,{});
    for (auto line : {&main,&earlier,&later}) live.appendRail(line->trafficPath());
    live.update(.78f,villages);
    const auto stop=live.cart(0).position;
    requireRail(live.construct(StrategyCampaign::Mine,280),"Build during a crossing");
    live.appendRail({});
    live.appendRail({});
    live.appendRail(extension.trafficPath());
    live.update(0,villages);
    requireRail(live.traffic().waiting(0) && !live.traffic().hidden(0) && live.cart(0).position==stop &&
                !live.traffic().waiting(2) && !live.traffic().hidden(2),
                "Growing a block must not hide a safe waiting cart");
    for (int tick=0;tick<1500;++tick) {
        liveTrips.advance(live,.01f);
        checkSeparation(live,main,0,earlier,1);
        checkSeparation(live,main,0,later,2);
        checkSeparation(live,main,0,extension,5);
    }
    requireRail(liveTrips.arrivals[1]>0 && liveTrips.arrivals[2]>0,"Resume through the extended block");

    Economy shared;
    Trips sharedTrips;
    for (int i=0;i<2;++i) shared.appendRail(east.trafficPath());
    for (int tick=0;tick<3000;++tick) {
        sharedTrips.advance(shared,.01f);
        checkSeparation(shared,east,0,east,1);
    }
    requireRail(sharedTrips.arrivals[0]>3 && sharedTrips.arrivals[1]>3,"A shared loading bay releases between trips");
    requireRail(shared.ore(0)==72 && shared.ore(1)==72,"A shared loading bay preserves both mines' yield");
    shared.disconnect(0);
    shared.update(10,villages);
    requireRail(shared.ore(0)==72 && shared.deliveryProgress(0)==0 && shared.ore(1)==96 &&
                !shared.traffic().waiting(1),"Only the disconnected mine stops producing");

    TileModel meadow({},+[](int,int){return Biome::GRASS;});
    // Even when several mines approach the depot from the same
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

    // Retire the trunk first, then several intermediate branches. No
    // surviving path may stop at a former turnout or change its travel time.
    std::array<MineRail,8> network;
    for (std::size_t i=0;i<district.size();++i)
        requireRail(network[i].build(renderer,meadow,district[i]),"Build the shared rail fixture");
    int remaining=8;
    for (int removed : {0,3,1,6,5,4,2,7}) {
        MineRail::retire(network,removed,meadow);
        --remaining;
        RailTraffic traffic;
        int roots=0;
        for (std::size_t i=0;i<network.size();++i) {
            const auto& line=network[i].alignment();
            const auto path=network[i].trafficPath();
            traffic.append(path);
            if (line.points.empty()) {
                requireRail(path.track.empty() && line.nodes.empty(),"Retired routes no longer reserve a corridor");
                continue;
            }
            requireRail(line.length==district[i].length && node(line.nodes.back())==node(district[i].nodes.back()),
                        "Keep the original delivery distance");
            if (line.turnout<0) ++roots;
            else requireRail(line.parentLine<i && !network[line.parentLine].alignment().points.empty(),
                             "Every branch reaches a surviving trunk");
        }
        requireRail(roots==(remaining ? 1 : 0) && int(traffic.junctions().size())==remaining-roots,
                    "Remove obsolete switches but keep one continuous line to the depot");
        if (remaining==1) {
            // The final spur needs a larger texture than it had at its old switch.
            const auto door=network.back().trafficPath().track.back();
            const Camera camera{1,32-std::round(door.x),32-std::round(door.y)};
            SDL_SetRenderDrawColor(renderer,0,0,0,255);
            SDL_RenderClear(renderer);
            for (auto& line : network) line.drawTrack(renderer,camera,1);
            const SDL_Rect sample{32,32,1,1};
            auto* image=SDL_RenderReadPixels(renderer,&sample);
            Uint8 r,g,b,a;
            requireRail(image && SDL_ReadSurfacePixel(image,0,0,&r,&g,&b,&a) && (r || g || b),
                        "The promoted branch draws all the way into the depot");
            SDL_DestroySurface(image);
        }
    }

    // A switch reservation must not split merchant updates and change when
    // goods are paid for. Compare an operating district to the same free lines.
    Economy districtTrade;
    districtTrade.update(12000,villages); // Fund all seven extensions before connecting the traders.
    for (std::size_t i=1;i<district.size();++i)
        requireRail(districtTrade.construct(StrategyCampaign::Mine,district[i].length),"Fund the mining district");
    districtTrade.update(24,villages);
    for (int i=0;i<3;++i) districtTrade.connectTrader(i,44);
    districtTrade.setHallLevel(0,5);
    districtTrade.setMineLevel(5,20);
    auto independent=districtTrade;
    for (std::size_t i=0;i<district.size();++i) {
        MineRail line;
        requireRail(line.build(renderer,meadow,std::move(district[i])),"Build a district line");
        auto path=line.trafficPath();
        // The founding mines occupy one line per village.
        if (path.parentLine) path.parentLine+=VillageRoster::rivals.size();
        districtTrade.appendRail(std::move(path));
        if (i==0) for (int base : VillageRoster::rivals) districtTrade.appendRail({});
    }
    requireRail(districtTrade.traffic().junctions().size()==7,"Simulate all seven switches");
    // Start all eight carts together, with different cycle lengths.
    auto dispatch=districtTrade;
    dispatch.update(0,{});
    std::set<std::size_t> delivered;
    for (int tick=0;tick<120*32;++tick) {
        dispatch.update(1.f/32,villages);
        for (int mine=0;mine<int(district.size());++mine) {
            const auto line=dispatch.mineLine(0,mine);
            const auto cart=dispatch.cart(line);
            if (dispatch.traffic().waiting(line))
                requireRail(cart.position==0,"Reserve the whole route before leaving the mine");
            if (cart.position==1 && cart.load<1) delivered.insert(line);
        }
    }
    requireRail(delivered.size()==district.size(),"Every mine gets a turn at the shared depot");
    for (int second=0;second<600;++second) {
        if (second%60==0)
            requireRail(districtTrade.upgradeMarket()==independent.upgradeMarket(),"Same market upgrade schedule");
        districtTrade.update(1,villages);
        independent.update(1,villages);
        requireRail(districtTrade.ore(0)==independent.ore(0),"Traffic cannot change the trading balance");
        for (int i=0;i<3;++i)
            requireRail(districtTrade.trade().goods(i)==independent.trade().goods(i) &&
                        districtTrade.trade().merchant(i).deliveries==independent.trade().merchant(i).deliveries,
                        "Merchant sales and deliveries stay on schedule");
    }
    requireRail(districtTrade.trade().complete(),"Test the final trading bonus under load");

    Economy works;
    works.update(144,villages);
    requireRail(works.construct(StrategyCampaign::Mine,576) && works.construct(StrategyCampaign::Mine,96),
                "Plan a short branch while the trunk is under construction");
    for (int i=0;i<VillageRoster::villageCount;++i) works.appendRail({});
    works.appendRail(east.trafficPath());
    auto shortLine=south.trafficPath();
    shortLine.parentLine=VillageRoster::villageCount;
    shortLine.turnout=70;
    works.appendRail(std::move(shortLine));
    works.update(4,villages);
    requireRail(works.trackProgress(6)==1 && works.deliveryProgress(6)==0,"Wait until the trunk is ready");
    requireRail(works.orePerSecond(0)==2.5,"An unfinished trunk keeps its branches out of the rate");
    works.update(2.1f,villages);
    requireRail(works.deliveryProgress(6)>0,"Dispatch when the trunk reaches the depot");
    const auto trip=works.deliveryProgress(6);
    works.destroyMine(0,1);
    works.update(1,villages);
    requireRail(!works.running(5) && works.running(6) && works.deliveryProgress(6)>trip,
                "Losing the original mine keeps shared track open to the depot");
    requireRail(works.trackProgress(5)==1,"A working branch keeps the shared trunk visible during repairs");
    works.setMineIntact(0,1,true);
    works.update(0,villages);
    requireRail(works.running(5) && works.running(6),"Repair restores the original mine without rebuilding the switch");

    const auto station=TileModel::tileToWorld(70,64);
    MineRail first,extra;
    requireRail(first.build(renderer,meadow,MineRoute::plan(meadow,{},TileModel::tileToWorld(64,64),station)),
                "Plan a starting track");
    const std::array existing{&first.alignment()};
    auto route=MineRoute::plan(meadow,{},TileModel::tileToWorld(60,68),station,existing);
    const float length=route.length;
    requireRail(extra.build(renderer,meadow,std::move(route)),"Plan a second line to the same depot");
    const auto connect=[&](Economy& e) {
        e.appendRail(first.trafficPath());
        for (int base : VillageRoster::rivals) e.appendRail({});
        e.appendRail(extra.trafficPath());
        e.update(0,villages);
    };
    Economy town;
    town.update(24,villages);
    requireRail(town.construct(StrategyCampaign::Mine,length),"Pay for a second mine");
    auto freeLine=town;
    connect(town);
    requireRail(!town.traffic().junctions().empty(),"Attach a switch at the common depot");
    const auto end=first.trafficPath().track.back();
    const auto turnout=town.traffic().junctions().back().point;
    requireRail(std::hypot(turnout.x-end.x,turnout.y-end.y)>6,"Place the turnout outside the depot door");
    const int balance=town.ore(0);
    bool restored=false;
    for (int tick=0;tick<6000;++tick) {
        town.update(.01f,villages);
        freeLine.update(.01f,villages);
        checkSeparation(town,first,0,extra,5);
        requireRail(town.ore(0)==freeLine.ore(0),"Two mines keep their own rates before and after reload");
        if (!restored && tick>1200 && (town.traffic().waiting(0) || town.traffic().waiting(5))) {
            requireRail(town.orePerSecond(0)==freeLine.orePerSecond(0) && town.orePerSecond(0)>2.5,
                        "Waiting at a turnout preserves the displayed rate of both mines");
            std::stringstream save;
            town.writeHome(save);
            Economy loaded;
            requireRail(loaded.readHome(save,std::array{length}),"Read a village while waiting");
            connect(loaded);
            for (int i : {0,5})
                requireRail(loaded.deliveryProgress(i)==town.deliveryProgress(i) &&
                            loaded.cart(i).position==town.cart(i).position && loaded.cart(i).load==town.cart(i).load,
                            "Preserve production and cart progress independently");
            requireRail(loaded.traffic().waiting(0)==town.traffic().waiting(0) &&
                        loaded.traffic().waiting(5)==town.traffic().waiting(5),"Rebuild clearance from saved clocks");
            town=std::move(loaded);
            restored=true;
        }
    }
    requireRail(restored && town.ore(0)>balance+90,"A rebuilt approach keeps delivering after reload");
}
