#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <queue>
#include <span>
#include <vector>
#include "game/model/iso_bases.h"

// Ground coordinates stay independent of zoom, elevation and draw order.
struct MineRoute {
    std::vector<SDL_FPoint> points;
    float length = 0;
    static constexpr float reach = 640;

    bool crosses(const IsoBases::Placement& site) const {
        return std::any_of(points.begin(),points.end(),[&](SDL_FPoint p) {
            return std::abs(site.foot.x-p.x)<site.buildingHalfWidth()+14 &&
                   std::abs(site.foot.y-p.y)<TileModel::structureHalfHeight+14;
        });
    }

    // All building feet are snapped to tile centers. Search a finer grid so
    // tracks can curve around the foundations between two isometric tiles.
    static MineRoute plan(TileModel& terrain, const IsoBases& village, SDL_FPoint mine, SDL_FPoint station,
                          std::span<const MineRoute* const> existing = {}, bool doorSpurs = true) {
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
                const auto f=building.foot;
                if (std::abs(f.x-p.x)>=building.buildingHalfWidth()+12) continue;
                // Keep the moving cart in front of the sprite or well behind it.
                const float rear=!doorSpurs ? 16.f : building.kind==StrategyCampaign::Tower ? 92.f : 74.f;
                if (p.y-f.y<16 && p.y-f.y>-rear) return false;
            }
            // The new mine has no foundation in the collision map yet.
            return !doorSpurs || std::abs(p.x-mine.x)>=40 || p.y>=mine.y+16 || p.y<=mine.y-74;
        };
        struct Cell {
            float cost=std::numeric_limits<float>::infinity();
            int parent=-1;
            int open=-1;
            bool shared=false;
        };
        std::vector<Cell> cells(width*height);
        // Prefer separate approaches so carts remain visible. A crossing or a
        // short common approach is still possible when space is tight.
        const auto preferClear=[&](SDL_FPoint p) {
            const int cx=sx+static_cast<int>(std::round((p.x-mine.x)/step));
            const int cy=sy+static_cast<int>(std::round((p.y-mine.y-16)/step));
            for (int y=std::max(0,cy-1);y<=std::min(cy+1,height-1);++y)
                for (int x=std::max(0,cx-1);x<=std::min(cx+1,width-1);++x)
                    cells[y*width+x].shared=true;
        };
        for (const auto* rail : existing) for (auto p : rail->points) preferClear(p);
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
        const auto estimate=[&](int i) {
            return std::hypot(float(i%width-end%width),float(i/width-end/width))*step;
        };
        while (!queue.empty()) {
            const auto [score,i]=queue.top();
            queue.pop();
            if (i==end) break;
            const auto& cell=cells[i];
            if (score>cell.cost+estimate(i)+0.01f) continue;
            const auto a=position(i);
            const float altitude=terrain.getElevationAtWorld(a.x,a.y);
            for (auto d : directions) {
                const int x=i%width+d.x, y=i/width+d.y;
                if (x<0 || y<0 || x>=width || y>=height) continue;
                const int next=y*width+x;
                if (!open(next)) continue;
                // Neither wheel may cut across a corner of a river or a wall.
                if (d.x && d.y && (!open(i+d.x) || !open(i+d.y*width))) continue;
                const auto b=position(next);
                const float rise=std::abs(terrain.getElevationAtWorld(b.x,b.y)-altitude);
                const bool turn=cell.parent>=0 && next-i!=i-cell.parent;
                const float cost=cell.cost+step*(d.x && d.y ? 1.414214f : 1.f)+rise*1.5f+
                                 (turn ? 3.f : 0.f)+(cells[next].shared ? 7.f : 0.f);
                if (cost>=cells[next].cost) continue;
                cells[next].cost=cost;
                cells[next].parent=i;
                queue.emplace(cost+estimate(next),next);
            }
        }
        if (cells[end].parent<0) return {};

        std::vector<SDL_FPoint> line;
        for (int i=end;i>=0;i=cells[i].parent) line.push_back(position(i));
        std::reverse(line.begin(),line.end());
        MineRoute route;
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
            add({mine.x,mine.y-4});
            add({mine.x,mine.y+10});
        } else add(line.front());
        for (std::size_t i=1;i<line.size();++i) {
            const auto a=line[i-1], b=line[i];
            for (float t : {.25f,.75f}) add({std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)});
        }
        if (doorSpurs) {
            add({station.x,station.y+10});
            add({station.x,station.y-4});
        } else add(line.back());
        return route;
    }
};
