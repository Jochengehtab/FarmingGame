#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

// The two axes run down-right and up-right on screen. The same floor plan
// drives the isometric drawing, keyboard collision and click-to-walk routes.
struct PowerHouse {
    struct Tile {
        int u,v;
        bool operator==(const Tile&) const = default;
        Tile operator+(Tile d) const { return {u+d.u,v+d.v}; }
    };
    static constexpr std::array<Tile,8> directions{{
        {1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,-1},{1,-1},{-1,1}
    }};
    // Each bay has its own floor and rear service aisle. Columns and rows
    // are coordinates in the projected image, two tiles apart on each axis.
    static constexpr int side=56, firstRow=-8, lastRow=14;
    static constexpr std::array<Tile,5> rooms{{{3,3},{14,12},{23,23},{34,32},{43,43}}};
    static constexpr Tile start=rooms.front();
    static constexpr Tile exit=rooms.back();
    static constexpr int index(Tile p) { return (p.u+8)*(side+8)+p.v+8; }
    static int distance(Tile a,Tile b) { return std::abs(a.u-b.u)+std::abs(a.v-b.v); }
    static bool deck(Tile p) {
        const int col=p.u+p.v, row=p.u-p.v;
        if (col<0 || col>94 || row<firstRow || row>lastRow) return false;
        // The aisle is continuous apart from the three retractable bridges.
        if (std::abs(row)<=3) return true;
        const int offset=std::abs((col+4)%20-10);
        if (offset>8 || row+offset>20 || offset-row>13) return false;
        if (row<-6) return offset<=5;
        if (row<=9) return true;
        return offset<=6 && (col<34 || col>58 || row<=12);
    }
    static int span(Tile p) {
        const int col=p.u+p.v;
        if (col>=35 && col<=37) return 1;
        if (col>=55 && col<=57) return 2;
        if (col>=75 && col<=77) return 3;
        return 0;
    }
    enum Equipment { Press, Sorter, Wreck, Vat };
    struct Fixture { Equipment kind; int x,y; };
    static constexpr std::array fixtures{
        Fixture{Wreck,64,96}, Fixture{Press,368,-82}, Fixture{Vat,296,160},
        Fixture{Press,624,-76}, Fixture{Press,990,-85}, Fixture{Wreck,690,148},
        Fixture{Sorter,948,155}, Fixture{Sorter,1280,-76}, Fixture{Press,1664,-74},
        Fixture{Wreck,1344,139}, Fixture{Sorter,1568,144},
        Fixture{Vat,1920,-71}, Fixture{Wreck,2304,-78}, Fixture{Vat,2020,152},
        Fixture{Vat,2200,152}, Fixture{Wreck,2600,-74}, Fixture{Vat,2890,146}
    };
    int opened=0;
    Tile goal() const { return rooms[opened+1]; }

    struct Point { float x,y; };
    static Point project(Tile p) { return {32.f*(p.u+p.v),16.f*(p.u-p.v)}; }
    static Tile tile(Point p) {
        return {int(std::round(p.x/64+p.y/32)),int(std::round(p.x/64-p.y/32))};
    }
    bool floor(Point p) const {
        const auto cell=tile(p);
        return deck(cell) && span(cell)<=opened;
    }
    // Test the footprint, not the hero's head. Its centre never snaps to a tile.
    bool clear(Point p) const {
        if (!floor({p.x-7,p.y}) || !floor({p.x+7,p.y}) ||
            !floor({p.x,p.y-4}) || !floor({p.x,p.y+4})) return false;
        const auto blocked=[&](float x,float y,float width,float depth) {
            return std::abs(p.x-x)<width && std::abs(p.y-y)<depth;
        };
        for (auto room:rooms) {
            const auto q=project(room);
            if (blocked(q.x,q.y-56,room==start ? 66.f : 51.f,20)) return false;
        }
        for (auto f:fixtures)
            if (blocked(float(f.x),float(f.y),68,24)) return false;
        return true;
    }
    bool walkable(Tile p) const { return deck(p) && clear(project(p)); }

    static constexpr float speed=142;
    Point walk(Point p,float dx,float dy,float seconds) const {
        const float length=std::hypot(dx,dy);
        if (!length || seconds<=0) return p;
        const float travel=seconds*speed;
        const int steps=int(std::ceil(travel/2));
        dx*=travel/(length*steps);
        dy*=travel/(length*steps);
        for (int i=0;i<steps;++i) {
            if (clear({p.x+dx,p.y+dy})) p={p.x+dx,p.y+dy};
            else if (dx && clear({p.x+dx,p.y})) p.x+=dx;
            else if (dy && clear({p.x,p.y+dy})) p.y+=dy;
        }
        return p;
    }

    bool direct(Point a,Point b) const {
        const float dx=b.x-a.x,dy=b.y-a.y;
        const int steps=std::max(1,int(std::ceil(std::hypot(dx,dy)/2)));
        for (int i=1;i<=steps;++i)
            if (!clear({a.x+dx*i/steps,a.y+dy*i/steps})) return false;
        return true;
    }

    // Returned in reverse order so a walker can pop its next step.
    std::vector<Tile> route(Tile from,Tile to) const {
        if (!walkable(from) || !walkable(to) || from==to) return {};
        constexpr int count=(side+8)*(side+8);
        std::array<Tile,count> queue,previous;
        std::array<bool,count> seen{};
        int tail=1;
        queue[0]=from;
        seen[index(from)]=true;
        for (int i=0;i<tail;++i) {
            for (Tile d:directions) {
                const auto p=queue[i]+d;
                if (!walkable(p) || seen[index(p)] || !direct(project(queue[i]),project(p))) continue;
                previous[index(p)]=queue[i];
                if (p==to) {
                    std::vector<Tile> path;
                    for (auto q=p;q!=from;q=previous[index(q)]) path.push_back(q);
                    return path;
                }
                seen[index(p)]=true;
                queue[tail++]=p;
            }
        }
        return {};
    }
};
