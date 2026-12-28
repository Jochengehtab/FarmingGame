#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "game/model/mine_route.h"
#include "game/model/trade_road.h"

namespace {
void requireLayout(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr,"%s\n",message); std::exit(1); }
}

void checkVillagePaths(TileModel& terrain, SDL_FPoint start, const IsoBases& bases) {
    std::array<SDL_FPoint,VillageRoster::villageCount> houses{};
    for (const auto& building:bases.buildings)
        if (building.kind==StrategyCampaign::Hall) houses[building.base]=building.foot;
    terrain.levelVillages(houses);
    std::array<std::array<int,5>,VillageRoster::villageCount> structures{};
    int infirmaries=0;
    for (const auto& building : bases.buildings) {
        requireLayout(building.base>=0 && building.base<VillageRoster::villageCount && building.enemy==(building.base!=0),
                      "Each structure belongs to its own village");
        requireLayout(terrain.fitsSurface(building.foot,false) && terrain.canOccupy(building.foot),
                      "Buildings stand on separate dry foundations");
        if (building.kind==StrategyCampaign::Infirmary) {
            requireLayout(!building.enemy && terrain.fitsSurfaceRect(building.foot,34,20) &&
                          !terrain.coversStairs(building.foot,28),"The home infirmary has a clear dry plot");
            ++infirmaries;
        } else ++structures.at(building.base).at(building.kind);
        terrain.addStructureFootprint(building.foot,building.buildingHalfWidth());
    }
    requireLayout(infirmaries==1,"Exactly one home infirmary");
    for (const auto& counts : structures)
        requireLayout(counts==std::array{1,1,1,1,1},"Each village has a hall, workshop, mine, tower and depot");

    std::array<MineRoute,VillageRoster::villageCount> lines;
    SDL_FPoint hall{};
    for (int base=0;base<VillageRoster::villageCount;++base) {
        SDL_FPoint mine{}, station{};
        for (const auto& building : bases.buildings) {
            if (building.base!=base) continue;
            if (building.kind==StrategyCampaign::Mine) mine=building.foot;
            if (building.kind==StrategyCampaign::Depot) station=building.foot;
            if (!base && building.kind==StrategyCampaign::Hall) hall=building.foot;
        }
        const auto route=MineRoute::plan(terrain,bases,mine,station);
        requireLayout(route.length>192,"Every founding railway reaches its depot around the tower");
        for (auto p : route.points) requireLayout(!terrain.isWaterAt(p),"Founding tracks stay on land");
        lines[base]=route;
    }

    const std::array rails{&lines[0],&lines[1],&lines[2],&lines[3],&lines[4]};
    const auto roads=TradeRoad::plan(terrain,bases,hall,rails);
    for (const auto& road : roads) {
        requireLayout(road.path.length>150 && road.at(0).y==hall.y+16 && road.at(road.path.length).y==road.stall.y+16,
                      "Trade connects the home hall to three reachable market stalls");
        requireLayout(road.blocks({StrategyCampaign::Mine,road.at(road.path.length/2),false}),
                      "Detect a foundation that requires a trader detour");
        for (std::size_t j=1;j<road.path.points.size();++j)
            requireLayout(!terrain.crossesLedge(road.path.points[j-1],road.path.points[j]),
                          "A trader never cuts across an unmarked ledge");
        for (float d=0;d<road.path.length;d+=1) {
            const auto p=road.at(d);
            requireLayout(terrain.canOccupy(p) && terrain.fitsSurfaceRect(p,5,3),
                          "A trader stays on dry land clear of rocks and foundations");
        }
    }

    // Flood again after installing the foundations so a blocked crossing cannot pass the test.
    constexpr int radius=64, side=radius*2+1;
    const auto center=TileModel::worldToTile(start.x,start.y);
    const int left=static_cast<int>(center.x)-radius, top=static_cast<int>(center.y)-radius;
    const auto index=[&](Point p){return (p.y-top)*side+p.x-left;};
    constexpr std::array<Point,4> steps{{{1,0},{0,1},{-1,0},{0,-1}}};
    std::array<bool,side*side> reached{};
    std::vector<Point> queue{{left+radius,top+radius}};
    requireLayout(terrain.canOccupy(start),"The flower hero starts outside all structures");
    reached[index(queue.front())]=true;
    for (std::size_t i=0;i<queue.size();++i) {
        for (auto d : steps) {
            const Point next{queue[i].x+d.x,queue[i].y+d.y};
            if (next.x<left || next.y<top || next.x>=left+side || next.y>=top+side || reached[index(next)]) continue;
            const auto foot=TileModel::tileToWorld(next.x,next.y);
            const auto previous=TileModel::tileToWorld(queue[i].x,queue[i].y);
            if (!terrain.canOccupy(foot) || terrain.isWaterAt(foot) || terrain.crossesLedge(previous,foot)) continue;
            reached[index(next)]=true;
            queue.push_back(next);
        }
    }
    const auto tile=[](SDL_FPoint foot) {
        const auto p=TileModel::worldToTile(foot.x,foot.y);
        return Point{static_cast<int>(p.x),static_cast<int>(p.y)};
    };
    for (const auto& building : bases.buildings) {
        const auto p=tile(building.foot);
        requireLayout(std::any_of(steps.begin(),steps.end(),[&](Point d){
            return reached.at(index({p.x+d.x,p.y+d.y}));
        }),"All buildings can be approached by land");
    }
    requireLayout(bases.allies.size()==VillageRoster::home.size() &&
                  bases.enemyPosts.size()==4, "Four rival camps alongside the home roster");
    std::array<std::vector<SDL_FPoint>,VillageRoster::villageCount> troops{{{start}}};
    for (int base : VillageRoster::rivals) {
        troops[base]=bases.enemyPosts[base-1];
        requireLayout(troops[base].size()==11,"One hero and ten troops at each enemy camp");
    }
    for (const auto& ally : bases.allies) troops[0].push_back(ally.foot);
    const auto projectedY=[&](SDL_FPoint p){return p.y-terrain.getElevationAtWorld(p.x,p.y);};
    for (std::size_t i=0;i<troops.size();++i) {
        for (auto foot : troops[i]) {
            requireLayout(reached.at(index(tile(foot))) && terrain.fitsSurface(foot,false),
                          "Each post is reachable and safely on land");
            for (const auto& building : bases.buildings) {
                const float dy=projectedY(foot)-projectedY(building.foot);
                requireLayout(std::abs(foot.x-building.foot.x)>=70 || dy<=-90 || dy>=50,
                              "Buildings do not cover the initial troop positions");
            }
            for (std::size_t j=0;j<i;++j)
                for (auto rival : troops[j])
                    requireLayout(std::hypot(foot.x-rival.x,foot.y-rival.y)>=165,
                                  "Opposing troops do not attack on spawn");
        }
    }
}
} // namespace

void checkBaseLayout() {
    {
        using C=StrategyCampaign;
        const IsoBases::Placement workshop{C::Workshop,{192,0},false};
        const IsoBases::Placement tower{C::Tower,{256,-64},false};
        requireLayout(!workshop.overlaps(tower.kind,tower.foot) && !tower.overlaps(workshop.kind,workshop.foot),
                      "A tower fits one tile across and two rows behind the barracks");
        requireLayout(workshop.overlaps(C::Tower,{224,-16}) && workshop.overlaps(C::Mine,workshop.foot),
                      "Both corners and centres of occupied foundations stay blocked");
        requireLayout(!tower.overlaps(C::Mine,{320,-64}) && tower.overlaps(C::Hall,{320,-64}),
                      "Side clearance depends on the width of both foundations");
        TradeRoad east;
        east.stall={320,-96};
        for (int x=192;x<=320;x+=8) east.path.points.push_back({float(x),-80});
        requireLayout(!east.blocks(tower),"A market and its passing merchant leave the tower plot free");
        requireLayout(east.blocks({C::Tower,{224,-80},false}) && east.blocks({C::Tower,east.stall,false}),
                      "Distinguish a free plot from one on a stall or a trade path");
        requireLayout(east.path.crosses(tower),"A rail line still reserves space for the cart");
    }
    for (unsigned seed:{0u,1u,315u,storySeed}) {
        const Selection site{true,MAP_WIDTH/2,MAP_HEIGHT/2,{},seed};
        TileModel land(site), reload(site);
        IsoBases bases,copy;
        const auto start=bases.findStart(land);
        requireLayout(start && copy.findStart(reload) && bases.buildings.size()==copy.buildings.size(),
                      "Generate all five villages twice from the same world seed");
        std::array<SDL_FPoint,VillageRoster::villageCount> halls{};
        for (std::size_t i=0;i<bases.buildings.size();++i) {
            const auto& a=bases.buildings[i];
            const auto& b=copy.buildings[i];
            requireLayout(a.base==b.base && a.kind==b.kind && a.foot.x==b.foot.x && a.foot.y==b.foot.y,
                          "Save replay uses identical founding positions and order");
            if (a.kind==StrategyCampaign::Hall) halls[a.base]=a.foot;
        }
        for (int i=1;i<VillageRoster::villageCount;++i) for (int j=0;j<i;++j)
            requireLayout(std::hypot(halls[i].x-halls[j].x,halls[i].y-halls[j].y)>1250,
                          "Spread all four rivals away from the player and one another");
        checkVillagePaths(land,*start,bases);
    }
    {
        // A narrow strip fits all founding structures. A larger connected
        // area lies beyond the channel and should take precedence.
        const auto shore=+[](int x,int y) {
            return std::abs(x+y-126)<=14 || x+y>=180 ? Biome::GRASS : Biome::SHALLOW_WATER;
        };
        TileModel land({},shore);
        IsoBases fresh;
        const auto start=fresh.findStart(land);
        requireLayout(start && start->y>=180*16,"Prefer broad land when there is a choice");
        requireLayout(land.isWaterAt(TileModel::tileToWorld(80,80)),"The channel remains navigable");
        TileModel strip({},+[](int x,int y) {
            return std::abs(x+y-126)<=14 ? Biome::GRASS : Biome::SHALLOW_WATER;
        });
        IsoBases fallback;
        requireLayout(fallback.findStart(strip).has_value(),"A narrow island still gets a village");
    }
    {
        TileModel land({});
        IsoBases bases;
        requireLayout(bases.findStart(land).has_value(),"Found a village on the default terrain");
        std::array<SDL_FPoint,VillageRoster::villageCount> halls{};
        for (const auto& b:bases.buildings) if (b.kind==StrategyCampaign::Hall) halls[b.base]=b.foot;
        land.levelVillages(halls);
        const auto center=TileModel::worldToTile(halls[0].x,halls[0].y);
        int clear=0;
        for (int y=-16;y<=16;++y) for (int x=-16;x<=16;++x) {
            const auto p=TileModel::tileToWorld(center.x+x,center.y+y);
            const auto distance=std::hypot(p.x-halls[0].x,p.y-halls[0].y);
            if (distance<192 || distance>448 || !land.fitsSurfaceRect(p,34,20) ||
                land.coversStairs(p,28) || land.treeIn(p,36,24)) continue;
            bool flat=true;
            const auto h=land.getElevationAtWorld(p.x,p.y);
            for (int i:{-1,1}) for (int j:{-1,1})
                if (std::abs(land.getElevationAtWorld(p.x+i*34,p.y+j*20)-h)>=1) flat=false;
            if (flat) ++clear;
        }
        requireLayout(clear>=230,"Leave flat, clear hut-sized terrain around the home village");
    }
    {
        TileModel land({},+[](int,int){return Biome::GRASS;});
        const auto start=TileModel::tileToWorld(64,64);
        IsoBases original,restored;
        requireLayout(original.place(land,start),"Find a site for the ore depot");
        const auto home=[](const IsoBases& village,StrategyCampaign::Kind kind) {
            for (const auto& site : village.buildings) if (!site.enemy && site.kind==kind) return site.foot;
            return SDL_FPoint{};
        };
        requireLayout(restored.place(land,start),"Regenerate the founding sites");
        for (auto kind : {StrategyCampaign::Hall,StrategyCampaign::Workshop,StrategyCampaign::Mine,StrategyCampaign::Depot}) {
            const auto before=home(original,kind),after=home(restored,kind);
            requireLayout(before.x==after.x && before.y==after.y,"Founding sites stay fixed on reload");
        }
    }
    for (const Selection selection : {Selection{},Selection{true,112,64,{62,140,60,255}},
                                      Selection{true,80,48,{230,230,230,255}}}) {
        TileModel terrain(selection);
        IsoBases bases;
        SDL_FPoint start{};
        bool placed=false;
        for (int tile=32;tile<=256 && !placed;tile+=16) {
            start=TileModel::tileToWorld(tile,tile);
            placed=bases.place(terrain,start);
        }
        requireLayout(placed,"A generated world fits five accessible villages");
        checkVillagePaths(terrain,start,bases);
    }
    const auto mine=TileModel::tileToWorld(64,64), station=TileModel::tileToWorld(70,64);
    TileModel coast({},+[](int x,int y) {
        return x==67 && y>=63 && y<=65 ? Biome::SHALLOW_WATER : Biome::GRASS;
    });
    const auto bend=MineRoute::plan(coast,{},mine,station);
    requireLayout(bend.length>std::hypot(station.x-mine.x,station.y-mine.y),"Rails detour around a pond");
    for (auto p : bend.points) requireLayout(coast.fitsSurfaceRect(p,7,7),"Both rails clear the shoreline");
    TileModel cut({},+[](int x,int) {return x==67 ? Biome::DEEP_WATER : Biome::GRASS;});
    requireLayout(MineRoute::plan(cut,{},mine,station).points.empty(),"No railway across an impassable river");
    TileModel meadow({},+[](int,int){return Biome::GRASS;});
    const auto east=TileModel::tileToWorld(68,60);
    {
        using C=StrategyCampaign;
        const std::array roads{TradeRoad{east,MineRoute::plan(meadow,{},mine,east,{},false)}};
        const auto& road=roads.front();
        const auto p=TileModel::tileToWorld(67,62);
        const auto start=road.path.points.front(), end=road.path.points.back();
        for (auto kind : {C::Tower,C::Wall,C::Mine,C::BuilderHut}) {
            const IsoBases::Placement site{kind,p,false};
            const auto bypass=road.detour(meadow,{},site,roads,{},{});
            requireLayout(road.blocks(site) && bypass.path.length>road.path.length && !bypass.blocks(site),
                          "A new foundation diverts the merchant without modifying the surveyed road");
            const auto first=bypass.at(0), last=bypass.at(bypass.path.length);
            requireLayout(first.x==start.x && first.y==start.y && last.x==end.x && last.y==end.y,
                          "The stall and both entrances stay fixed");
            const SDL_FPoint foot{end.x-5,end.y};
            const auto same=bypass.at(bypass.closestDistance(foot));
            requireLayout(std::hypot(foot.x-same.x,foot.y-same.y)<.001,
                          "A trader past the detour stays on the same spot between nodes");
            for (float d=0;d<bypass.path.length;d+=1) {
                const auto q=bypass.at(d);
                requireLayout(meadow.fitsSurfaceRect(q,5,3) && !site.blocksTrader(q) &&
                              !meadow.crossesLedge(q,bypass.at(d+1)),
                              "A trading detour clears the site and uses walkable ground");
            }
        }
        requireLayout(road.detour(meadow,{},{C::Wall,east,false},roads,{},{}).path.points.empty(),
                      "A stall cannot be displaced by moving its road");
        IsoBases barrier;
        for (int j=-10;j<=10;++j)
            if (j) barrier.buildings.push_back({C::Wall,{p.x,p.y+j*24.f},false});
        requireLayout(road.detour(meadow,barrier,{C::Wall,p,false},roads,{},{}).path.points.empty(),
                      "Refuse a foundation that seals the only trade passage");
    }
    const auto first=MineRoute::plan(meadow,{},mine,east);
    IsoBases defended;
    const IsoBases::Placement tower{StrategyCampaign::Tower,TileModel::tileToWorld(67,63),false};
    defended.buildings.push_back(tower);
    requireLayout(first.crosses(tower),"A new building may not replace an existing track");
    const auto detour=MineRoute::plan(meadow,defended,mine,east);
    requireLayout(detour.length>first.length,"A tower built first makes the next route go around it");
    const std::array existing{&first};
    const auto parallel=MineRoute::plan(meadow,{},TileModel::tileToWorld(60,68),east,existing);
    int shared=0;
    for (auto p : parallel.points)
        if (std::any_of(first.points.begin(),first.points.end(),[&](SDL_FPoint q) {
                return std::hypot(p.x-q.x,p.y-q.y)<12;
            })) ++shared;
    requireLayout(!first.points.empty() && !parallel.points.empty() && shared<20,
                  "A second cart gets a separate approach across open ground");
    TileModel island({},+[](int x,int y) {
        return x>=18 && x<=25 && y>=18 && y<=25 ? Biome::GRASS : Biome::DEEP_WATER;
    });
    IsoBases bases;
    requireLayout(!bases.place(island,TileModel::tileToWorld(20,20)) && bases.buildings.empty(),
                  "A tiny island cannot leave a partial village");
}
