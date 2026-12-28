#pragma once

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
    static constexpr int side=21;
    static constexpr std::array<Tile,5> rooms{{{3,3},{9,3},{9,11},{16,11},{16,18}}};
    static constexpr Tile start=rooms.front();
    static constexpr Tile exit=rooms.back();
    static constexpr int index(Tile p) { return p.u*side+p.v; }
    static int distance(Tile a,Tile b) { return std::abs(a.u-b.u)+std::abs(a.v-b.v); }
    static bool deck(Tile p) {
        for (auto r:rooms)
            if (std::abs(p.u-r.u)<=2 && std::abs(p.v-r.v)<=2 && distance(p,r)<4) return true;
        return (p.u>=3 && p.u<=9 && std::abs(p.v-3)<=1) ||
               (p.v>=3 && p.v<=11 && std::abs(p.u-9)<=1) ||
               (p.u>=9 && p.u<=16 && std::abs(p.v-11)<=1) ||
               (p.v>=11 && p.v<=18 && std::abs(p.u-16)<=1);
    }
    // Each switch extends the next span across the shaft.
    static int span(Tile p) {
        if (p.v>=6 && p.v<=8 && std::abs(p.u-9)<=1) return 1;
        if (p.u>=12 && p.u<=13 && std::abs(p.v-11)<=1) return 2;
        if (p.v>=14 && p.v<=15 && std::abs(p.u-16)<=1) return 3;
        return 0;
    }
    int opened=0;
    Tile goal() const { return rooms[opened+1]; }
    bool walkable(Tile p) const {
        if (!deck(p) || span(p)>opened) return false;
        for (auto r:rooms)
            if (p.u<r.u && p.u>=r.u-2 && p.v>r.v && p.v<=r.v+2) return false;
        return true;
    }

    // Returned in reverse order so a walker can pop its next step.
    std::vector<Tile> route(Tile from,Tile to) const {
        if (!walkable(from) || !walkable(to) || from==to) return {};
        std::array<Tile,side*side> queue,previous;
        std::array<bool,side*side> seen{};
        int tail=1;
        queue[0]=from;
        seen[index(from)]=true;
        for (int i=0;i<tail;++i) {
            for (Tile d: {Tile{1,0},Tile{0,1},Tile{-1,0},Tile{0,-1}}) {
                const auto p=queue[i]+d;
                if (!walkable(p) || seen[index(p)]) continue;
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
