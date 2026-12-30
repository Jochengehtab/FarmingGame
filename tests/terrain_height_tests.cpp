#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include "game/model/tile_model.h"
#include "game/model/entities/player.h"
#include "game/model/entities/skeleton_encounter.h"

static void checkHeight(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

static void checkFoundationDetours() {
    TileModel land({},+[](int,int){return Biome::GRASS;});
    const auto hall=TileModel::tileToWorld(64,64);
    const auto at=[&](float x,float y){return SDL_FPoint{hall.x+x,hall.y+y};};
    land.addStructureFootprint(hall,35);
    // A formation slot can line up exactly with the side of a building.
    checkHeight(!land.crossesStructure(at(35,-20),at(35,20)) &&
                !land.crossesStructure(at(34,-13),at(36,-11)),
                "A walk along a wall or tangent to its corner stays open");
    checkHeight(land.crossesStructure(at(34.995f,-20),at(35,20)) &&
                land.crossesStructure(at(35,20),at(34.995f,-20)),
                "A shallow cut across a foundation is blocked in both directions");
    // The nearest tile center is behind the corner. March in small steps
    // as in the game so a lost order cannot hide behind waypoint jumps.
    for (float side : {-1.f,1.f}) for (float dt : {1.f/60,.05f}) {
        auto p=at(38*side,-4);
        checkHeight(land.crossesStructure(p,at(32*side,-16)),"The start center is inaccessible");
        for (auto goal : {at(11*side,-36),at(-40*side,26),at(38*side,-4)}) {
            for (int step=0;step<4/dt && std::hypot(p.x-goal.x,p.y-goal.y)>1;++step) {
                const auto next=SkeletonEncounter::movementWaypoint(land,p,goal,true);
                const float dx=next.x-p.x,dy=next.y-p.y,gap=std::hypot(dx,dy);
                checkHeight(gap>.01f && SkeletonEncounter::clearPath(land,p,next,true),
                            "Every turn around the hall is reachable from the unit's feet");
                const float fraction=std::min(1.f,74*dt/gap);
                p={p.x+dx*fraction,p.y+dy*fraction};
                checkHeight(land.canOccupy(p),"A unit cannot walk inside the hall");
            }
            checkHeight(std::hypot(p.x-goal.x,p.y-goal.y)<=1,"A unit reaches both sides without oscillating");
        }
    }
}

static void checkBuiltStairs() {
    TileModel land({}),restored({});
    std::array<bool,4> orientations{};
    for (int y=16;y<96;++y) for (int x=16;x<96;++x) for (int bit:{1,2}) {
        const TileModel::Stair stair{x,y,bit};
        const int u=stair.nextX(),v=stair.nextY();
        const int slope=land.terrace(u,v)-land.terrace(x,y);
        auto& seen=orientations[2*(bit-1)+(slope>0)];
        if (!slope || seen || !land.canBuildStair(stair)) continue;
        const auto p=stair.center(),a=TileModel::tileToWorld(x,y),b=TileModel::tileToWorld(u,v);
        checkHeight(land.stairNear({p.x,p.y-land.getElevationAtWorld(p.x,p.y)})==stair,
                    "The visible cliff selects the correct edge and orientation");
        checkHeight(!land.openStep(x,y,u,v,false) && !land.openStep(u,v,x,y,true),
                    "Cache both directions before building a crossing");
        land.addStructureFootprint(a,20);
        checkHeight(!land.buildStair(stair),"A building on a landing prevents construction");
        land.removeStructureFootprint(a);
        checkHeight(!land.openStep(x,y,u,v,false) && !land.openStep(u,v,x,y,true),
                    "A cleared foundation still leaves the cliff closed");
        checkHeight(land.buildStair(stair) && !land.buildStair(stair) && land.coversStairs(p,24),
                    "A stair reserves both landings and cannot be purchased twice");
        checkHeight(land.openStep(x,y,u,v,false) && land.openStep(u,v,x,y,true) &&
                    !land.crossesLedge(a,b) && !land.crossesLedge(b,a),
                    "Building opens both cached directions to walkers and swimmers");
        seen=true;
    }
    checkHeight(land.builtStairs().size()==4,"Build all four orientations");
    std::stringstream save;
    land.writeStairs(save);
    checkHeight(restored.readStairs(save) && std::ranges::equal(land.builtStairs(),restored.builtStairs()),
                "A saved crossing retains its edge");
    for (const auto& s:land.builtStairs())
        checkHeight(restored.openStep(s.x,s.y,s.nextX(),s.nextY(),false),"Reloaded stairs are usable");
    TileModel invalid({});
    const auto first=land.builtStairs().front();
    const auto record=std::to_string(first.x)+" "+std::to_string(first.y)+" "+std::to_string(first.bit);
    for (const auto& tail:{record,std::string("-1 5 1"),std::string("4 8 3"),std::string("1")}) {
        std::istringstream bad("STAIRS1 2 "+record+" "+tail);
        checkHeight(!invalid.readStairs(bad) && invalid.builtStairs().empty() && invalid.canBuildStair(first),
                    "Invalid crossings cannot leave a partial shortcut in the map");
    }
}

static void checkStairs(SDL_Renderer* renderer) {
    TileModel terrain({}), other({});
    // Visit the same area in reverse order to expose chunk or stair-block seams.
    for (int y=103;y>=8;--y) for (int x=103;x>=8;--x) other.stairsAt(x,y);
    // The old field produced small, closed depressions at these coordinates.
    // Flood each contour so a change of absolute height won't mask a new pit.
    for (Point center : {Point{85,264},Point{151,372},Point{392,707},Point{319,127}}) {
        for (int level=terrain.terrace(center.x,center.y);level<4;++level) {
            std::vector<Point> area{center};
            for (std::size_t i=0;i<area.size() && area.size()<40;++i) {
                for (Point d : {Point{1,0},Point{-1,0},Point{0,1},Point{0,-1}}) {
                    const Point p{area[i].x+d.x,area[i].y+d.y};
                    if (terrain.terrace(p.x,p.y)>level) continue;
                    if (std::none_of(area.begin(),area.end(),[&](Point q){return q.x==p.x && q.y==p.y;}))
                        area.push_back(p);
                }
            }
            checkHeight(area.size()>=40,"No small isolated crater remains at a former hollow");
        }
    }
    // A cached crossing must respect new and demolished buildings, including
    // when the building and the approaching unit occupy different chunks.
    TileModel road({},[](int,int){return Biome::GRASS;});
    const auto step=[&]{return road.openStep(31,30,32,30,true);};
    const auto foundation=TileModel::tileToWorld(32,30);
    road.levelVillages(std::span(&foundation,1));
    checkHeight(step(),"Open crossing before construction");
    road.addStructureFootprint(foundation,20);
    checkHeight(!step(),"Construction immediately blocks cached routes");
    road.removeStructureFootprint(foundation);
    checkHeight(step(),"Demolition immediately reopens cached routes");
    int open=0, closed=0, detours=0, clustered=0, remote=0;
    bool walked=false, jumped=false;
    for (int y=8;y<=103;++y) for (int x=8;x<=103;++x) {
        const auto mask=terrain.stairsAt(x,y);
        for (bool water : {false,true}) {
            const auto a=TileModel::tileToWorld(x,y), b=TileModel::tileToWorld(x+1,y);
            checkHeight(terrain.openStep(x,y,x+1,y,water)==SkeletonEncounter::clearPath(terrain,a,b,water),
                        "Cached edges preserve water, rock and terrace collisions");
        }
        checkHeight(mask==other.stairsAt(x,y) && terrain.terrace(x,y)==other.terrace(x,y),
                    "The same region always has the same cliffs and stairs");
        for (int bit : {1,2}) {
            const int dx=bit==1,dy=bit==2;
            const auto a=TileModel::tileToWorld(x,y), b=TileModel::tileToWorld(x+dx,y+dy);
            const int delta=terrain.terrace(x+dx,y+dy)-terrain.terrace(x,y);
            const bool stairs=mask&bit;
            checkHeight(std::abs(delta)<=1 && (!stairs || (delta && !terrain.isWaterAt(a) && !terrain.isWaterAt(b))),
                        "Every stair connects successive dry terraces");
            const bool blocked=delta && !stairs;
            checkHeight(terrain.crossesLedge(a,b)==blocked && terrain.crossesLedge(b,a)==blocked,
                        "Only rendered crossings admit movement in both directions");
            if (!delta) continue;
            // Count nearby stairs along the same height transition, including
            // those on the other side of a generation block or around a bend.
            int nearest=1000;
            for (int j=y-8;j<=y+8;++j) for (int i=x-8;i<=x+8;++i) {
                const int nearby=terrain.stairsAt(i,j);
                for (int d:{1,2}) {
                    if (!(nearby&d) || (x==i && y==j && bit==d)) continue;
                    if (2*terrain.terrace(x,y)+delta!=terrain.terrace(i,j)+terrain.terrace(i+(d==1),j+(d==2))) continue;
                    const int u=2*(x-i)+dx-(d==1),v=2*(y-j)+dy-(d==2);
                    nearest=std::min(nearest,u*u+v*v);
                }
            }
            if (stairs) clustered+=nearest<=36;
            else remote+=nearest>256;
            const auto corner=TileModel::tileToWorld(x+1,y+1);
            checkHeight(terrain.crossesLedge(a,corner) && terrain.crossesLedge(corner,a),
                        "A diagonal across the very end of a ledge cannot skip a stair");
            if (stairs) {
                ++open;
                const auto edgeA=TileModel::tileToWorld(x+.48f*dy,y+.48f*dx);
                const auto edgeB=TileModel::tileToWorld(x+dx+.48f*dy,y+dy+.48f*dx);
                checkHeight(terrain.crossesLedge(edgeA,edgeB),"A stair does not unlock the adjoining corners");
                if (!walked) {
                    checkHeight(terrain.coversStairs(a,28),"Construction preserves the stair landing");
                    Player hero(renderer,&terrain);
                    checkHeight(hero.setFootPosition(a),"Stand at the foot of a stair");
                    for (auto target : {b,a}) {
                        for (int i=0;i<12;++i) { hero.moveToward(target,.05); hero.update(.05); }
                        auto p=hero.getFootPosition();
                        checkHeight(std::hypot(p.x-target.x,p.y-target.y)<1,"Walk up and down the same stair");
                    }
                    walked=true;
                }
                continue;
            }
            ++closed;
            if (!jumped) {
                Player hero(renderer,&terrain);
                checkHeight(hero.setFootPosition(a),"Place the hero beside a blocked drop");
                hero.jump();
                hero.moveToward(b,.4);
                hero.update(.4);
                checkHeight(terrain.crossesLedge(hero.getFootPosition(),b),"A jump cannot bypass a cliff");
                jumped=true;
            }
            if (detours>=20 || closed%9!=0) continue;
            auto p=a;
            for (int step=0;step<40 && std::hypot(p.x-b.x,p.y-b.y)>1;++step) {
                const auto q=SkeletonEncounter::movementWaypoint(terrain,p,b,true);
                checkHeight(!terrain.crossesLedge(p,q),"A smoothed route never cuts across a cliff");
                p=q;
            }
            checkHeight(std::hypot(p.x-b.x,p.y-b.y)<1,"A unit finds a detour via stairs to the neighbouring tile");
            ++detours;
        }
    }
    checkHeight(open>20 && closed>open*3 && walked && jumped && detours==20,
                "Stairs are selective and tested on a range of actual ledges");
    checkHeight(clustered*20<open && remote*10<closed,
                "Stairs spread along ledges without bunching or leaving long stretches inaccessible");
}

void checkTerrainHeights(SDL_Renderer* renderer) {
    checkFoundationDetours();
    checkStairs(renderer);
    checkBuiltStairs();
    TileModel world(Selection{}), repeated(Selection{});
    float minimum = TileModel::maxElevation, maximum = 0.0f;
    bool sampledWater = false, sampledLand = false, sampledRaisedSeam = false, sampledLedge = false;
    std::array<bool, 5> plateaus{};
    // Sample both banks of the new river as well as the high ground beyond.
    for (int y = 0; y <= 192; y += 3) {
        for (int x = 0; x <= 192; x += 3) {
            const float h = world.getElevationAtVertex(x, y);
            minimum = std::min(minimum, h);
            maximum = std::max(maximum, h);
            checkHeight(h >= 0 && h <= TileModel::maxElevation, "Height map stays within the bounded relief range");
            checkHeight(h == repeated.getElevationAtVertex(x, y), "The same selection reproduces exactly the same height map");
            const float stepX = std::abs(h - world.getElevationAtVertex(x + 1, y));
            const float stepY = std::abs(h - world.getElevationAtVertex(x, y + 1));
            checkHeight(stepX < 16 && stepY < 16, "Terrace edges retain valid isometric triangles");
            sampledLedge |= stepX > 7 || stepY > 7;
            if (stepX == 0 && stepY == 0) {
                for (std::size_t i = 0; i < plateaus.size(); ++i)
                    if (h == TileModel::lowland + i * TileModel::terraceRise) plateaus[i] = true;
            }
            // Screen-space clicks must still land on the rendered point on
            // both sides of the diagonal, including terraces above the old cap.
            for (float dx : {-0.33f, 0.33f}) {
                const auto foot = TileModel::tileToWorld(x + dx, static_cast<float>(y));
                const auto picked = world.groundAtProjection({foot.x, foot.y - world.getElevationAtWorld(foot.x, foot.y)});
                checkHeight(std::abs(picked.y - foot.y) < 0.01f, "Projected orders and foundations follow the relief");
            }
            if (TileModel::isWaterBiome(world.getBiome(x, y))) {
                sampledWater = true;
                checkHeight(h == 0 && world.getElevationAtVertex(x + 1, y) == 0
                    && world.getElevationAtVertex(x, y + 1) == 0
                    && world.getElevationAtVertex(x + 1, y + 1) == 0,
                    "Every water diamond has four level surface vertices");
                for (const auto bank : {Point{x - 1, y}, {x + 2, y + 1}, {x, y - 1}, {x + 1, y + 2}}) {
                    checkHeight(world.getElevationAtVertex(bank.x, bank.y) < 2.0f,
                                "The first step away from water forms a gentle beach, not a cliff");
                }
                const auto wet = TileModel::tileToWorld(x + 0.2f, y - 0.2f);
                checkHeight(world.getElevationAtWorld(wet.x, wet.y) == 0, "Swimmers and water particles remain at water level");
            }
        }
    }
    checkHeight(sampledLedge && std::all_of(plateaus.begin(), plateaus.end(), [](bool found){return found;}),
                "The seeded map includes ledges and all five flat terraces");
    checkHeight(sampledWater && maximum - minimum > 12, "Visible relief exists alongside flat rivers and lakes");
    for (int y = 2; y < 64; y += 2) {
        const auto left = TileModel::tileToWorld(31.5f - 0.0001f, y + 0.25f);
        const auto right = TileModel::tileToWorld(31.5f + 0.0001f, y + 0.25f);
        const float a = world.getElevationAtWorld(left.x, left.y);
        const float b = world.getElevationAtWorld(right.x, right.y);
        checkHeight(std::abs(a - b) < 0.01f, "Shared height vertices remain seamless across chunk borders");
        sampledRaisedSeam |= a > 0.1f;
    }
    checkHeight(sampledRaisedSeam, "Chunk seam checks include raised dry terrain");

    // A triangle's centroid must have the mean vertex height. Test both rendered
    // triangles, including a non-planar quad where bilinear sampling would differ.
    for (int y = 4; y < 80 && !sampledLand; ++y) {
        for (int x = 4; x < 80 && !sampledLand; ++x) {
            if (world.getBiome(x, y) == Biome::ROCK || TileModel::isWaterBiome(world.getBiome(x, y))) continue;
            const std::array<float, 4> heights{world.getElevationAtVertex(x, y), world.getElevationAtVertex(x + 1, y),
                world.getElevationAtVertex(x + 1, y + 1), world.getElevationAtVertex(x, y + 1)};
            if (std::abs(heights[0] + heights[2] - heights[1] - heights[3]) < 0.02f) continue;
            const auto a = TileModel::tileToWorld(x + 1.0f / 6, y - 1.0f / 6);
            const auto b = TileModel::tileToWorld(x - 1.0f / 6, y + 1.0f / 6);
            checkHeight(std::abs(world.getElevationAtWorld(a.x, a.y) - (heights[0] + heights[1] + heights[2]) / 3) < 0.001f,
                        "Player height matches the renderer's first triangle");
            checkHeight(std::abs(world.getElevationAtWorld(b.x, b.y) - (heights[0] + heights[2] + heights[3]) / 3) < 0.001f,
                        "Player height matches the renderer's second triangle");
            Player player(renderer, &world);
            checkHeight(player.setPosition(a.x - 32, a.y - 58), "Place the character on a raised slope");
            checkHeight(std::abs(player.getElevation() - world.getElevationAtWorld(a.x, a.y)) < 0.001f,
                        "Character rendering uses the height directly beneath its feet");
            sampledLand = true;
        }
    }
    checkHeight(sampledLand, "Triangle and character placement checks cover a non-planar land tile");
    Selection winterSelection{};
    winterSelection.selectionColor = {SNOW.r, SNOW.g, SNOW.b, SNOW.a};
    TileModel winter(winterSelection);
    int snowTiles = 0;
    for (int y = 4; y < 32; y += 3)
        for (int x = 4; x < 32; x += 3)
            snowTiles += winter.getBiome(x,y) == Biome::SNOW;
    checkHeight(snowTiles > 40, "Snow selections generate snowy terrain on the dry ground");

    std::puts("Seeded terraces, flat water, chunk seams and matching character elevation passed.");
}
