#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>
#include <vector>
#include "game/model/tile_model.h"
#include "game/model/village_roster.h"

struct IsoBases {
    struct Placement {
        StrategyCampaign::Kind kind;
        SDL_FPoint foot;
        bool enemy;
        int base = 0; // index into VillageRoster::names

        bool overlaps(StrategyCampaign::Kind other,SDL_FPoint position) const {
            const bool wall=kind==StrategyCampaign::Wall || other==StrategyCampaign::Wall;
            // Use ground contact, independent of roof height and zoom. Leave
            // a walking gap and keep buildings out of the next row of doors.
            const Placement neighbour{other,position,false};
            return std::abs(foot.x-position.x)<buildingHalfWidth()+neighbour.buildingHalfWidth()+8 &&
                   std::abs(foot.y-position.y)<2*TileModel::structureHalfHeight+(wall?8:16);
        }

        bool blocksTrader(SDL_FPoint p) const {
            // Merchants walk 16 units in front of each entrance. Allow the
            // same clearance behind a new building as when laying the road.
            return std::abs(foot.x-p.x)<buildingHalfWidth()+12 && std::abs(foot.y-p.y)<16;
        }

        float buildingHalfWidth() const {
            if (kind==StrategyCampaign::Stairs) return 24.f;
            if (kind==StrategyCampaign::WheatField) return 28.f;
            constexpr std::array widths{35.0f, 30.0f, 28.0f, 25.0f, 30.0f};
            if (kind==StrategyCampaign::BuilderHut || kind==StrategyCampaign::Boathouse ||
                kind==StrategyCampaign::Infirmary) return 28.f;
            return kind==StrategyCampaign::Wall ? 18.f : widths[kind];
        }
    };

    static constexpr auto alliedRoles = [] {
        std::array<StrategyCampaign::Kind, VillageRoster::home.size()> roles{};
        for (std::size_t i=0;i<roles.size();++i) roles[i]=VillageRoster::home[i].kind;
        return roles;
    }();

    std::vector<Placement> buildings, allies;
    std::array<std::vector<SDL_FPoint>,VillageRoster::rivals.size()> enemyPosts;

    // A narrow island may have room for the founding buildings only.
    std::optional<SDL_FPoint> findStart(TileModel& terrain, bool spread=true, bool world=false) {
        for (bool preferRoom : {true,false}) {
            const int end=preferRoom ? 128 : TILE_SIZE-64;
            for (int tile=64;tile<end;tile+=16) {
                for (auto p : {Point{tile,tile},Point{tile,tile-16},Point{tile-16,tile}}) {
                    const auto foot=TileModel::tileToWorld(p.x,p.y);
                    if (place(terrain,foot,preferRoom,spread)) {
                        if (world && spread) placeRemoteVillages(terrain);
                        return foot;
                    }
                }
            }
        }
        return {};
    }

    // A named world covers the entire diamond. Reuse the same local foundation
    // and post checks at four distant sites, keeping every building's save slot.
    void placeRemoteVillages(TileModel& terrain) {
        const auto seed=terrain.terrainSeed();
        std::uint32_t roll=std::uint32_t(seed^(seed>>32));
        const auto offset=[&]() { roll=roll*1664525u+1013904223u; return int(roll>>24); };
        const bool flip=offset()>=128;
        for (int base : VillageRoster::rivals) {
            for (int attempt=0;attempt<24;++attempt) {
                // Disjoint sectors for both pairs, even when the seed mirrors the map.
                int x=(base==3 ? 755 : base==4 ? 355 : 155)+offset();
                int y=(base==4 ? 355 : 790)+offset();
                if (flip==(base==1)) std::swap(x,y);
                IsoBases local;
                if (!local.place(terrain,TileModel::tileToWorld(x,y),false,false,base)) continue;
                for (auto& site:buildings) if (site.base==base) {
                    for (const auto& candidate:local.buildings)
                        if (candidate.base==base && candidate.kind==site.kind) site.foot=candidate.foot;
                }
                enemyPosts[base-1]=std::move(local.enemyPosts[base-1]);
                break;
            }
        }
    }

    bool place(TileModel& terrain, SDL_FPoint initial, bool preferRoom=false, bool spread=false, int singleRival=0) {
        if (!terrain.fitsSurface(initial,false) || !terrain.canOccupy(initial)) return false;
        const auto center = TileModel::worldToTile(initial.x, initial.y);
        const Point start{static_cast<int>(std::round(center.x)),static_cast<int>(std::round(center.y))};
        // Leave room for detours within the 72-tile marching horizon.
        const int radius = spread ? 54 : 32, size = radius * 2 + 1;
        const int left = start.x - radius, top = start.y - radius;
        const auto key = [&](Point p) { return (p.y - top) * size + p.x - left; };
        const auto inRange = [&](Point p) {
            return p.x >= left && p.x < left + size && p.y >= top && p.y < top + size;
        };
        std::vector<int> distance(size*size,-1);
        std::vector<Point> queue(size*size);
        constexpr std::array<Point,4> directions{{{1,0},{0,1},{-1,0},{0,-1}}};
        queue[0] = start;
        distance[key(start)] = 0;
        int count = 1;
        for (int i = 0; i < count; ++i) {
            for (auto direction : directions) {
                const Point next{queue[i].x + direction.x, queue[i].y + direction.y};
                if (!inRange(next) || distance[key(next)] >= 0) continue;
                const auto foot = TileModel::tileToWorld(next.x,next.y);
                if (terrain.isWaterAt(foot) || !terrain.canOccupy(foot)) continue;
                distance[key(next)] = distance[key(queue[i])] + 1;
                queue[count++] = next;
            }
        }
        // Four corner buildings with a clear path between and around them. Requiring a
        // walkable rim means their foundations cannot sever a narrow land bridge.
        constexpr std::array<Point,4> footprint{{{0,0},{3,0},{0,3},{3,3}}};
        constexpr std::array kinds{StrategyCampaign::Hall, StrategyCampaign::Workshop,
                                   StrategyCampaign::Mine, StrategyCampaign::Tower};
        const auto canBuild = [&](Point hall) {
            for (int dy=-1; dy<=4; ++dy) {
                for (int dx=-1; dx<=4; ++dx) {
                    const Point p{hall.x+dx,hall.y+dy};
                    if (!inRange(p) || distance[key(p)]<0) return false;
                }
            }
            return true;
        };
        // Relative to the hall, with the hero in front and room at each flank.
        // Leave extra space for the rivals and their health bars in front of the rails.
        constexpr std::array<Point,45> posts{{
            {6,6},{3,6},{6,3},
            {5,5},{2,5},{5,2},{-3,0},{0,-3},{-3,-3},{5,7},{7,5},{1,6},{6,1},{7,7},
            {-5,-2},{-4,1},{-2,-5},{1,-4},{-2,4},{4,-2},{4,8},{8,4},{-5,-5},{7,9},{9,7},
            {4,6},{6,4},{3,7},{7,3},{4,4},{6,8},{8,6},{5,9},{9,5},{8,8},
            {-4,-4},{-2,-4},{-4,-2},{-1,-5},{-5,-1},{-3,3},{3,-3},{-2,2},{2,-2},{0,-4}
        }};
        const auto project = [&](SDL_FPoint foot) {
            return SDL_FPoint{foot.x,foot.y-terrain.getElevationAtWorld(foot.x,foot.y)};
        };
        const auto world = [](Point hall, Point offset) {
            return TileModel::tileToWorld(hall.x+offset.x,hall.y+offset.y);
        };
        const auto courtyard = [](Point hall) {
            return TileModel::tileToWorld(hall.x+1.5f,hall.y+1.5f);
        };
        const auto gap = [](SDL_FPoint a, SDL_FPoint b) { return std::hypot(a.x-b.x,a.y-b.y); };

        // Each camp occupies at most 220 world pixels around its courtyard. The
        // remaining 170 pixels exceed the initial detection range of either hero.
        constexpr float extent=220, separation=2*extent+170;
        // A river bend can squeeze two camps onto the same narrow bank.
        // Try another site before accepting a compact island layout. Keep
        // existing saves on their original foundations.
        const float minimumGap=spread && preferRoom && terrain.riverOutlet() ? 1280.f : separation;
        std::vector<Point> sites;
        for (int i=1;i<count;++i)
            if (canBuild(queue[i])) sites.push_back(queue[i]);
        std::array<SDL_FPoint,VillageRoster::villageCount> centers{};
        const int end=singleRival ? singleRival+1 : VillageRoster::villageCount;
        std::array<SDL_FPoint,VillageRoster::villageCount> barracks{};
        SDL_FPoint infirmary{};
        IsoBases result;
        // Separate sectors, with integer bearings shared by the map and the simulation.
        constexpr std::array<Point,8> bearings{{{48,12},{36,26},{-22,34},{-49,10},
                                                {-46,-16},{-30,-30},{21,-35},{46,-18}}};
        const auto seed=terrain.terrainSeed();
        const auto roll=std::uint32_t(seed^(seed>>32))*2654435761u;
        for (int base=singleRival;base<end;++base) {
            const auto sizeNeeded=base ? VillageRoster::companies[base-1]->size() : VillageRoster::home.size();
            SDL_FPoint ideal=singleRival ? initial : base==0 ? SDL_FPoint{initial.x+96,initial.y-64}
                : SDL_FPoint{centers[0].x+(base==1 ? separation : base==2 ? -separation : 0),
                             centers[0].y+(base==3 ? separation : base==4 ? -separation : 0)};
            if (base && spread) {
                const auto bearing=bearings[((roll>>29)+std::array{0,0,4,2,6}[base])%bearings.size()];
                const int scale=base==1 ? 34 : 43;
                ideal={centers[0].x+scale*bearing.x,centers[0].y+scale*bearing.y};
            }
            struct Candidate { Point hall; float score; };
            std::vector<Candidate> options;
            for (Point hall : sites) {
                const auto point=courtyard(hall);
                if (base==0 && gap(point,initial)>extent) continue;
                if (!singleRival && std::any_of(centers.begin(),centers.begin()+base,
                        [&](SDL_FPoint other){ return gap(point,other)<minimumGap; })) continue;
                float score=gap(point,ideal)+2*distance[key(hall)];
                // On peninsulas prefer another bearing to a nearby neighbour.
                if (spread) for (int other=0;other<base;++other)
                    score+=3*std::max(0.f,1400-gap(point,centers[other]));
                options.push_back({hall,score});
            }
            std::stable_sort(options.begin(),options.end(),[](const auto& a,const auto& b){return a.score<b.score;});
            bool placed=false;
            for (const auto& option : options) {
                const auto hall=option.hall;
                std::array<SDL_FPoint,4> buildingsOnScreen;
                for (std::size_t i=0;i<footprint.size();++i)
                    buildingsOnScreen[i]=project(world(hall,footprint[i]));
                // Outside the leveled home courtyard the approach can shift by one terrace.
                const float rise=base ? TileModel::terraceRise : 0;
                const auto visible = [&](SDL_FPoint point) {
                    for (auto building : buildingsOnScreen) {
                        const float dy=point.y-building.y;
                        // Leave an extra terrace behind roofs before foundations are levelled.
                        if (std::abs(point.x-building.x)<72 && dy>-90-rise && dy<52+rise) return false;
                    }
                    return true;
                };
                std::vector<SDL_FPoint> occupied;
                if (base==0) {
                    if (!visible(project(initial))) continue;
                    occupied.push_back(project(initial));
                }
                std::vector<SDL_FPoint> positions;
                for (std::size_t i=base==0 ? 3 : 0;i<posts.size();++i) {
                    const auto offset=posts[i];
                    const Point p{hall.x+offset.x,hall.y+offset.y};
                    if (!inRange(p) || distance[key(p)]<=0) continue;
                    const auto foot=world(hall,offset);
                    if (gap(foot,courtyard(hall))>extent || !terrain.fitsSurface(foot,false)) continue;
                    const auto point=project(foot);
                    if (!visible(point) || std::any_of(occupied.begin(),occupied.end(),[&](SDL_FPoint other){
                        return std::abs(point.x-other.x)<56 && std::abs(point.y-other.y)<56;
                    })) continue;
                    positions.push_back(foot);
                    occupied.push_back(point);
                    if (positions.size()==sizeNeeded) break;
                }
                if (positions.size()!=sizeNeeded) continue;
                // Keep the rail terminal and courtyard clear. Place the barracks
                // on the flank and the home infirmary behind the guard posts.
                const auto findSite=[&](SDL_FPoint& site,Point offset,bool healing) {
                    const auto preferred=world(hall,offset);
                    float best=std::numeric_limits<float>::max();
                    for (int i=1;i<count;++i) {
                        const auto foot=TileModel::tileToWorld(float(queue[i].x),float(queue[i].y));
                        const float score=gap(foot,preferred);
                        if (score>=best || gap(foot,courtyard(hall))>(healing?extent:280)) continue;
                        if (healing && gap(foot,barracks[0])<100) continue;
                        const auto point=project(foot);
                        if (!visible(point) || (point.y>buildingsOnScreen[0].y+10 &&
                            std::abs(foot.x-buildingsOnScreen[0].x)<176)) continue;
                        if (std::any_of(occupied.begin(),occupied.end(),[&](SDL_FPoint post) {
                            return std::abs(point.x-post.x)<72 && post.y-point.y>-90-rise && post.y-point.y<52+rise;
                        })) continue;
                        if (!terrain.fitsSurfaceRect(foot,healing?34:30,healing?20:16) ||
                            terrain.coversStairs(foot,healing?28:30)) continue;
                        site=foot;
                        best=score;
                        if (!best) break;
                    }
                    return best!=std::numeric_limits<float>::max();
                };
                if (!findSite(barracks[base],base==2 ? Point{-3,3} : Point{3,-3},false)) continue;
                if (!base && !findSite(infirmary,{-5,-2},true)) continue;
                if (base==0 && preferRoom) {
                    // Sample actual hut-sized foundations across the expansion area.
                    // Exclude dry islands that are disconnected from the starting post.
                    int clear=0;
                    for (int y=-12;y<=12;y+=3) for (int x=-6;x<=6;x+=2) {
                        const Point p{hall.x+y+x,hall.y+y-x};
                        if (inRange(p) && distance[key(p)]>=0 &&
                            terrain.fitsSurfaceRect(TileModel::tileToWorld(p.x,p.y),34,20)) ++clear;
                    }
                    if (clear<51) return false; // At least 80% of 7 x 9 samples.
                }
                centers[base]=courtyard(hall);
                for (std::size_t i=0;i<kinds.size();++i)
                    result.buildings.push_back({kinds[i],world(hall,footprint[i]),base!=0,base});
                if (base==0) {
                    for (std::size_t i=0;i<positions.size();++i)
                        result.allies.push_back({alliedRoles[i],positions[i],false});
                } else result.enemyPosts[base-1]=std::move(positions);
                placed=true;
                break;
            }
            if (!placed) return false;
        }
        std::sort(result.buildings.begin(),result.buildings.end(),[](const Placement& a,const Placement& b) {
            return a.foot.y < b.foot.y;
        });
        // Move each workshop to the flank and leave the depot on the rail terminal.
        for (int base=singleRival;base<end;++base) {
            const auto workshop=std::find_if(result.buildings.begin(),result.buildings.end(),[&](const Placement& b) {
                return b.base==base && b.kind==StrategyCampaign::Workshop;
            });
            const auto terminal=workshop->foot;
            workshop->foot=barracks[base];
            result.buildings.push_back({StrategyCampaign::Depot,terminal,base!=0,base});
        }
        if (!singleRival) result.buildings.push_back({StrategyCampaign::Infirmary,infirmary,false});
        *this=std::move(result);
        return true;
    }
};
