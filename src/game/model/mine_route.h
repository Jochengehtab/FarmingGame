#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <queue>
#include <span>
#include <vector>
#include "game/model/iso_bases.h"

// Ground coordinates stay independent of zoom, elevation and draw order.
struct MineRoute {
    std::vector<SDL_FPoint> points;
    float length = 0;
    static constexpr float reach = 640;
    static constexpr float doorInset = 4;
    // Unbevelled construction grid. After the turnout both carts follow
    // the same nodes all the way to the ore depot.
    std::vector<SDL_FPoint> nodes;
    int turnout=-1;
    std::size_t parentLine=0;

    std::optional<SDL_FPoint> crossing(const IsoBases::Placement& site) const {
        for (auto p : points)
            if (std::abs(site.foot.x-p.x)<site.buildingHalfWidth()+14 &&
                std::abs(site.foot.y-p.y)<TileModel::structureHalfHeight+14) return p;
        return {};
    }

    bool crosses(const IsoBases::Placement& site) const {
        return crossing(site).has_value();
    }

    // All building feet are snapped to tile centers. Search a finer grid so
    // tracks can curve around the foundations between two isometric tiles.
    static MineRoute plan(TileModel& terrain, const IsoBases& village, SDL_FPoint mine, SDL_FPoint station,
                          std::span<const MineRoute* const> existing = {}, bool doorSpurs = true,
                          std::span<const SDL_FPoint> previousRoad = {},
                          std::span<const MineRoute* const> tradeRoads = {}) {
        const float gap=std::hypot(station.x-mine.x,station.y-mine.y);
        if (!std::isfinite(gap) || gap<64 || gap>reach) return {};
        constexpr int step=8, margin=24;
        const int dx=static_cast<int>(std::round((station.x-mine.x)/step));
        const int dy=static_cast<int>(std::round((station.y-mine.y)/step));
        const int width=std::abs(dx)+2*margin+1, height=std::abs(dy)+2*margin+1;
        const int sx=margin-std::min(0,dx), sy=margin-std::min(0,dy);
        const int start=sy*width+sx, end=start+dy*width+dx;
        const auto position=[&](int i) {
            return SDL_FPoint{mine.x+step*(i%width-sx),mine.y+16+step*(i/width-sy)};
        };
        const auto clear=[&](SDL_FPoint p) {
            if (!terrain.fitsSurfaceRect(p,11,11) || !terrain.canOccupy(p)) return false;
            for (const auto& building : village.buildings) {
                if (!doorSpurs) {
                    if (building.blocksTrader(p)) return false;
                    continue;
                }
                const auto f=building.foot;
                if (std::abs(f.x-p.x)>=building.buildingHalfWidth()+12) continue;
                // Keep the moving cart in front of the sprite or well behind it.
                const float rear=building.kind==StrategyCampaign::Tower ? 92.f : 74.f;
                if (p.y-f.y<16 && p.y-f.y>-rear) return false;
            }
            // The new mine has no foundation in the collision map yet.
            return !doorSpurs || std::abs(p.x-mine.x)>=40 || p.y>=mine.y+16 || p.y<=mine.y-74;
        };
        struct Cell {
            float cost=std::numeric_limits<float>::infinity();
            int parent=-1;
            int open=-1;
            bool shared=false, blocked=false, onRoad=false;
            unsigned char roadAxes=0;
            int join=-1;
        };
        std::vector<Cell> cells(width*height);
        // Prefer rejoining the old road near the works instead of moving a
        // merchant who is already far beyond the new foundation.
        for (auto p : previousRoad) {
            const int x=sx+static_cast<int>(std::round((p.x-mine.x)/step));
            const int y=sy+static_cast<int>(std::round((p.y-mine.y-16)/step));
            if (x>=0 && x<width && y>=0 && y<height) cells[y*width+x].onRoad=true;
        }
        // Cross a road in a short span instead of laying rails along it.
        // This is a soft cost: a narrow pass must not prevent construction.
        const auto axis=[](float x,float y){return x==0 ? 1 : y==0 ? 2 : x*y>0 ? 4 : 8;};
        for (const auto* road:tradeRoads) for (std::size_t n=1;n<road->points.size();++n) {
            const auto a=road->points[n-1], b=road->points[n];
            const int cx=sx+int(std::round((b.x-mine.x)/step));
            const int cy=sy+int(std::round((b.y-mine.y-16)/step));
            for (int y=std::max(0,cy-1);y<=std::min(cy+1,height-1);++y)
                for (int x=std::max(0,cx-1);x<=std::min(cx+1,width-1);++x)
                    cells[y*width+x].roadAxes|=axis(b.x-a.x,b.y-a.y);
        }
        // A new mine joins the existing tree at one free three-way turnout.
        // Roads still use the original soft preference for clear ground.
        const auto sameStation=[&](const MineRoute* rail) {
            return doorSpurs && !rail->nodes.empty() && rail->nodes.back().x==station.x &&
                   rail->nodes.back().y==station.y+16;
        };
        const bool branch=std::any_of(existing.begin(),existing.end(),sameStation);
        const auto distance=[](SDL_FPoint p,SDL_FPoint q) { return std::hypot(p.x-q.x,p.y-q.y); };
        const auto preferClear=[&](SDL_FPoint p) {
            const int cx=sx+static_cast<int>(std::round((p.x-mine.x)/step));
            const int cy=sy+static_cast<int>(std::round((p.y-mine.y-16)/step));
            for (int y=std::max(0,cy-1);y<=std::min(cy+1,height-1);++y)
                for (int x=std::max(0,cx-1);x<=std::min(cx+1,width-1);++x)
                    cells[y*width+x].shared=true;
        };
        for (const auto* rail : existing) for (auto p : rail->points) {
            preferClear(p);
            if (!branch) continue;
            const int centerX=sx+static_cast<int>(std::round((p.x-mine.x)/step));
            const int centerY=sy+static_cast<int>(std::round((p.y-mine.y-16)/step));
            for (int y=std::max(0,centerY-2);y<=std::min(height-1,centerY+2);++y)
                for (int x=std::max(0,centerX-2);x<=std::min(width-1,centerX+2);++x)
                    if (distance(p,position(y*width+x))<14) cells[y*width+x].blocked=true;
        }
        if (!existing.empty()) for (const auto& post : village.allies) preferClear(post.foot);
        const auto open=[&](int i) {
            if (cells[i].open<0) cells[i].open=clear(position(i));
            return cells[i].open!=0;
        };
        if (!open(start) || !open(end)) return {};
        using Entry=std::pair<float,int>;
        std::priority_queue<Entry,std::vector<Entry>,std::greater<>> queue;
        cells[start].cost=0;
        queue.emplace(gap,start);
        constexpr std::array<Point,8> directions{{{1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1}}};
        // Stop the search two grid steps before a switch. The last two
        // steps form a clear lead-in, with a matching tangent on the trunk.
        struct Join { std::size_t rail; int node, via; float cost; };
        std::vector<Join> joins;
        if (branch) for (std::size_t r=0;r<existing.size();++r) {
            const auto& rail=*existing[r];
            if (!sameStation(&rail)) continue;
            const auto& trunk=rail.nodes;
            float tail=0;
            for (int j=static_cast<int>(trunk.size())-2;j>=2;--j) {
                const auto p=trunk[j];
                tail+=distance(p,trunk[j+1]);
                if (tail<23 || distance(p,trunk.front())<28 || (rail.turnout>=0 && j>=rail.turnout)) continue;
                if (std::any_of(existing.begin(),existing.end(),[&](const auto* other) {
                    return other->turnout>=0 && distance(p,other->nodes[other->turnout])<42;
                })) continue;
                const int tx=sx+static_cast<int>((p.x-mine.x)/step);
                const int ty=sy+static_cast<int>((p.y-mine.y-16)/step);
                if (tx<2 || tx>=width-2 || ty<2 || ty>=height-2) continue;
                const int at=ty*width+tx;
                const SDL_FPoint tangent{trunk[j+1].x-p.x,trunk[j+1].y-p.y};
                if (p.x-trunk[j-1].x!=tangent.x || p.y-trunk[j-1].y!=tangent.y) continue;
                for (auto d : directions) {
                    const float along=d.x*tangent.x+d.y*tangent.y;
                    if (along<0 || d.x*tangent.y==d.y*tangent.x) continue;
                    const int via=at-d.x-d.y*width, head=via-d.x-d.y*width;
                    if (cells[head].blocked || !open(head) || !open(via) || !open(at)) continue;
                    if (d.x && d.y && (!open(at-d.x) || !open(at-d.y*width) ||
                                       !open(via-d.x) || !open(via-d.y*width))) continue;
                    const auto mid=position(via);
                    if (std::any_of(existing.begin(),existing.end(),[&](const auto* other) {
                        return std::any_of(other->points.begin(),other->points.end(),[&](auto q){
                            return distance(q,p)>16 && distance(q,mid)<11;
                        });
                    })) continue;
                    const float cost=tail*1.17f+distance(p,position(head))+(along==0 ? 20.f : 0.f);
                    auto& index=cells[head].join;
                    if (index<0 || cost<joins[index].cost) {
                        index=static_cast<int>(joins.size());
                        joins.push_back({r,j,via,cost});
                    }
                }
            }
        }
        if (branch && (joins.empty() || cells[start].blocked)) return {};
        int stop=end;
        float best=std::numeric_limits<float>::infinity();
        const auto estimate=[&](int i) {
            return std::hypot(float(i%width-end%width),float(i/width-end/width))*step;
        };
        while (!queue.empty()) {
            const auto [score,i]=queue.top();
            queue.pop();
            if (score>=best || (!branch && i==end)) break;
            const auto& cell=cells[i];
            if (cell.join>=0) {
                const auto& joint=joins[cell.join];
                const auto p=position(i), q=position(joint.via);
                const auto prev=position(cell.parent<0 ? i : cell.parent);
                const float along=(p.x-prev.x)*(q.x-p.x)+(p.y-prev.y)*(q.y-p.y);
                const float cost=cell.cost+joint.cost+(along==0 ? 8.f : 0.f);
                if (along>=0 && cost<best) { best=cost; stop=i; }
            }
            if (score>cell.cost+estimate(i)+0.01f) continue;
            const auto a=position(i);
            const float altitude=terrain.getElevationAtWorld(a.x,a.y);
            for (auto d : directions) {
                const int x=i%width+d.x, y=i/width+d.y;
                if (x<0 || y<0 || x>=width || y>=height) continue;
                const int next=y*width+x;
                if (cells[next].blocked || !open(next)) continue;
                // Neither wheel may cut across a corner of a river or a wall.
                if (d.x && d.y && (!open(i+d.x) || !open(i+d.y*width))) continue;
                const auto b=position(next);
                if (!doorSpurs && terrain.crossesLedge(a,b)) continue;
                const float rise=std::abs(terrain.getElevationAtWorld(b.x,b.y)-altitude);
                const bool turn=cell.parent>=0 && next-i!=i-cell.parent;
                const float cost=cell.cost+step*(d.x && d.y ? 1.414214f : 1.f)+rise*1.5f+
                                 (turn ? 3.f : 0.f)+(cells[next].shared ? 7.f : 0.f)+
                                 ((cells[next].roadAxes & axis(d.x,d.y)) ? 26.f : 0.f)+
                                 (!previousRoad.empty() && !cells[next].onRoad ? 3.f : 0.f);
                if (cost>=cells[next].cost) continue;
                cells[next].cost=cost;
                cells[next].parent=i;
                queue.emplace(cost+estimate(next),next);
            }
        }
        if (branch ? !std::isfinite(best) : cells[end].parent<0) return {};

        std::vector<SDL_FPoint> line;
        for (int i=stop;i>=0;i=cells[i].parent) line.push_back(position(i));
        std::reverse(line.begin(),line.end());
        MineRoute route;
        if (branch) {
            const auto& join=joins[cells[stop].join];
            const auto& trunk=existing[join.rail]->nodes;
            line.push_back(position(join.via));
            route.turnout=static_cast<int>(line.size());
            route.parentLine=join.rail;
            line.insert(line.end(),trunk.begin()+join.node,trunk.end());
        }
        if (doorSpurs) route.nodes=line;
        const auto add=[&](SDL_FPoint p) {
            if (!route.points.empty()) {
                const auto last=route.points.back();
                route.length+=std::hypot(p.x-last.x,p.y-last.y);
            }
            route.points.push_back(p);
        };
        // Short terminal spurs reach into the doors. Bevel only within
        // surveyed cells, preserving the clearance of the planned route.
        if (doorSpurs) {
            add({mine.x,mine.y-doorInset});
            add({mine.x,mine.y+10});
        } else add(line.front());
        for (std::size_t i=1;i<line.size();++i) {
            const auto a=line[i-1], b=line[i];
            if (!doorSpurs) add(b);
            else for (float t : {.25f,.75f}) add({std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)});
        }
        if (doorSpurs) {
            add({station.x,station.y+10});
            add({station.x,station.y-doorInset});
        }
        return route;
    }
};
