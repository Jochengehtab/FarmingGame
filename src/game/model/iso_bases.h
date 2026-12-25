#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>
#include "game/model/tile_model.h"
#include "game/model/village_roster.h"

struct IsoBases {
    struct Placement {
        StrategyCampaign::Kind kind;
        SDL_FPoint foot;
        bool enemy;
        int base = 0; // 0 flower hero, 1 dark marshal, 2 Brummfels

        float buildingHalfWidth() const {
            constexpr std::array widths{35.0f, 30.0f, 28.0f, 25.0f};
            if (kind==StrategyCampaign::BuilderHut) return 28.f;
            return kind==StrategyCampaign::Wall ? 18.f : widths[kind];
        }
    };

    static constexpr auto alliedRoles = [] {
        std::array<StrategyCampaign::Kind, VillageRoster::home.size()> roles{};
        for (std::size_t i=0;i<roles.size();++i) roles[i]=VillageRoster::home[i].kind;
        return roles;
    }();

    std::vector<Placement> buildings, allies;
    std::array<std::vector<SDL_FPoint>,2> enemyPosts;

    bool place(TileModel& terrain, SDL_FPoint initial) {
        if (!terrain.fitsSurface(initial,false) || !terrain.canOccupy(initial)) return false;
        const auto center = TileModel::worldToTile(initial.x, initial.y);
        const Point start{static_cast<int>(std::round(center.x)),static_cast<int>(std::round(center.y))};
        constexpr int radius = 32, size = radius * 2 + 1;
        const int left = start.x - radius, top = start.y - radius;
        const auto key = [&](Point p) { return (p.y - top) * size + p.x - left; };
        const auto inRange = [&](Point p) {
            return p.x >= left && p.x < left + size && p.y >= top && p.y < top + size;
        };
        std::array<int,size * size> distance;
        distance.fill(-1);
        std::array<Point,size * size> queue;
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
        constexpr std::array<Point,25> posts{{
            {6,6},{3,6},{6,3},
            {5,5},{2,5},{5,2},{-3,0},{0,-3},{-3,-3},{5,7},{7,5},{1,6},{6,1},{7,7},
            {-5,-2},{-4,1},{-2,-5},{1,-4},{-2,4},{4,-2},{4,8},{8,4},{-5,-5},{7,9},{9,7}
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
        std::vector<Point> sites;
        for (int i=1;i<count;++i)
            if (canBuild(queue[i])) sites.push_back(queue[i]);
        std::array<SDL_FPoint,3> centers{};
        constexpr std::array sizes{VillageRoster::home.size(),VillageRoster::marshal.size(),VillageRoster::golem.size()};
        IsoBases result;
        for (int base=0;base<3;++base) {
            const SDL_FPoint ideal=base==0 ? SDL_FPoint{initial.x+96,initial.y-64}
                : SDL_FPoint{centers[0].x+(base==1 ? separation : -separation),centers[0].y};
            struct Candidate { Point hall; float score; };
            std::vector<Candidate> options;
            for (Point hall : sites) {
                const auto point=courtyard(hall);
                if (base==0 && gap(point,initial)>extent) continue;
                if (std::any_of(centers.begin(),centers.begin()+base,
                        [&](SDL_FPoint other){ return gap(point,other)<separation; })) continue;
                options.push_back({hall,gap(point,ideal)+2*distance[key(hall)]});
            }
            std::stable_sort(options.begin(),options.end(),[](const auto& a,const auto& b){return a.score<b.score;});
            bool placed=false;
            for (const auto& option : options) {
                const auto hall=option.hall;
                std::array<SDL_FPoint,4> buildingsOnScreen;
                for (std::size_t i=0;i<footprint.size();++i)
                    buildingsOnScreen[i]=project(world(hall,footprint[i]));
                const auto visible = [&](SDL_FPoint point) {
                    for (auto building : buildingsOnScreen) {
                        const float dy=point.y-building.y;
                        if (std::abs(point.x-building.x)<72 && dy>-90 && dy<52) return false;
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
                    if (positions.size()==sizes[base]) break;
                }
                if (positions.size()!=sizes[base]) continue;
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
        *this=std::move(result);
        return true;
    }
};
