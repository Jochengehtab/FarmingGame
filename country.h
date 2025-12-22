#pragma once

#include "map.h"
#include "consts.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <iostream>


struct Segment {
    int x0, y0, x1, y1; 
};


class Country {
public:

    Country(Map& map, SDL_Rect rect, uint8_t id, int initialTroops)
        : map(map), rect(rect), id(id), troops(initialTroops)
    {
        // Dense membership bitset: 1 if (x,y) is owned by this country.
        claimed.assign(MAP_WIDTH * MAP_HEIGHT, 0);
    }

    void claim(int x, int y, int width, int height) {
        int xEnd = x + width;
        int yEnd = y + height;

        rect = SDL_Rect{ x, y, width, height };

        for (int yy = y; yy < yEnd; ++yy) {
            for (int xx = x; xx < xEnd; ++xx) {
                if (!isClaimed(idx(xx, yy))) {
                    map.setOwner(xx, yy, id);
                    addClaimed(xx, yy);
                }
            }
        }

        calculateBorder();
    }

    void removeOldClaim() {
        int xEnd = rect.x + rect.w;
        int yEnd = rect.y + rect.h;

        for (int yy = rect.y; yy < yEnd; ++yy) {
            for (int xx = rect.x; xx < xEnd; ++xx) {
                if (isClaimed(idx(xx, yy))) {
                    map.removeOwner(xx, yy);
                    removeClaimed(xx, yy);
                }
            }
        }

        border.clear();
    }

    inline void addClaimed(int x, int y) {
        if (!map.inBounds(x, y)) {
            return;
        }
        const int index = idx(x, y);

        if (!isClaimed(index)) {
            setClaimed(index);
            setX(index, x);
            setY(index, y);
        }
    }

    inline void removeClaimed(int x, int y) {
        if (!map.inBounds(x, y)) {
            return;
        }
        removeClaimed(idx(x, y));
    }

    void setX(int index, int x) {
        claimed[index] = x | (claimed[index] & 0b1111'1111'1111'1111'1111'0000'0000'0000);
    }

    int getX(int index) {
        return claimed[index] & 0b0000'0000'0000'0000'0000'1111'1111'1111;
    }

    void setY(int index, int y) {
        claimed[index] = (y << 12) | (claimed[index] & 0b1111'1111'0000'0000'0000'1111'1111'1111);
    }

    int getY(int index) {
        return (claimed[index] & 0b0000'0000'1111'1111'1111'0000'0000'0000) >> 12;
    }

    void setClaimed(int index) {
        claimed[index] = (1 << 24) | (claimed[index] & 0b1111'1110'1111'1111'1111'1111'1111'1111);
    }

    void removeClaimed(int index) {
         claimed[index] &= 0b1111'1110'1111'1111'1111'1111'1111'1111;
    }

    bool isClaimed(int index) {
        return claimed[index] & 0b0000'0001'0000'0000'0000'0000'0000'0000;
    }

    const std::vector<SDL_Point>& getBorder() const { return border; }

    // 8-neighborhood border
    void calculateBorder() {
        border.clear();
        border.reserve((rect.w + rect.h) * 2 + 64);

        for (int index = 0; index < static_cast<int>(claimed.size()); ++index) {
            if (!isClaimed(index)) continue;

            const int x = getX(index);
            const int y = getY(index);

            if (!map.inBounds(x, y)) continue;

            // Only borders on solid pixels
            if (!map.isSolid(x, y)) continue;

            bool edge = false;
            for (int k = 0; k < 8; ++k) {
                const int nx = x + OFFS8[k][0];
                const int ny = y + OFFS8[k][1];

                if (!map.inBounds(nx, ny)) {
                    edge = true;
                    break;
                }

                if (!isClaimed(idx(nx, ny))) {
                    edge = true;
                    break;
                }
            }

            if (edge) {
                border.push_back(SDL_Point{ x, y });
            }
        }
    }

    uint8_t getId() const { return id; }
    int& getTroops() { return troops; }
    const int& getTroops() const { return troops; }
    const SDL_Rect& getRect() const { return rect; }

private:
    Map& map;

    std::vector<uint32_t> claimed;
    std::vector<SDL_Point> border;

    SDL_Rect rect{0, 0, 0, 0};
    uint8_t id = 0;
    int troops = 0;

    static constexpr int OFFS8[8][2] = {
            {-1,-1}, {0,-1}, {1,-1},
            {-1, 0},         {1, 0},
            {-1, 1}, {0, 1}, {1, 1}
    };
};
