#pragma once

#include "src/game/model/map_model.h"
#include "game/core/consts.h"
#include <SDL3/SDL.h>

struct Segment {
    int x0, y0, x1, y1;
};

class Country {
public:
    Country(MapModel &map, const SDL_Rect rect, const uint8_t id, const int initialTroops)
        : map(map), rect(rect), id(id), troops(initialTroops) {
        // Dense membership bitset: 1 if (x,y) is owned by this country.
        claimed.assign(MAP_WIDTH * MAP_HEIGHT, 0);
    }

    void claim(const int x, const int y, const int width, const int height) {
        const int xEnd = x + width;
        const int yEnd = y + height;

        rect = SDL_Rect{x, y, width, height};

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
        const int xEnd = rect.x + rect.w;
        const int yEnd = rect.y + rect.h;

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

    void addClaimed(const int x, const int y) {
        if (!inBounds(x, y)) {
            return;
        }

        if (const int index = idx(x, y); !isClaimed(index)) {
            setClaimed(index);
            setX(index, x);
            setY(index, y);
        }
    }

    void removeClaimed(const int x, const int y) {
        if (!inBounds(x, y)) {
            return;
        }
        removeClaimed(idx(x, y));
    }

    void setX(const int index, const int x) {
        claimed[index] = x | (claimed[index] & 0b1111'1111'1111'1111'1111'0000'0000'0000);
    }

    [[nodiscard]] int getX(const int index) const {
        return claimed[index] & 0b0000'0000'0000'0000'0000'1111'1111'1111;
    }

    void setY(const int index, const int y) {
        claimed[index] = (y << 12) | (claimed[index] & 0b1111'1111'0000'0000'0000'1111'1111'1111);
    }

    [[nodiscard]] int getY(const int index) const {
        return (claimed[index] & 0b0000'0000'1111'1111'1111'0000'0000'0000) >> 12;
    }

    void setClaimed(const int index) {
        claimed[index] = (1 << 24) | (claimed[index] & 0b1111'1110'1111'1111'1111'1111'1111'1111);
    }

    void removeClaimed(const int index) {
        claimed[index] &= 0b1111'1110'1111'1111'1111'1111'1111'1111;
    }

    [[nodiscard]] bool isClaimed(const int index) const {
        return claimed[index] & 0b0000'0001'0000'0000'0000'0000'0000'0000;
    }

    [[nodiscard]] const std::vector<SDL_Point> &getBorder() const { return border; }

    // 8-neighborhood border
    void calculateBorder() {
        border.clear();
        border.reserve((rect.w + rect.h) * 2 + 64);

        for (int index = 0; index < static_cast<int>(claimed.size()); ++index) {
            if (!isClaimed(index)) continue;

            const int x = getX(index);
            const int y = getY(index);

            if (!inBounds(x, y)) continue;

            // Only borders on solid pixels
            if (!map.isSolid(x, y)) continue;

            bool edge = false;
            for (const auto k: OFFS8) {
                const int nx = x + k[0];
                const int ny = y + k[1];

                if (!inBounds(nx, ny)) {
                    edge = true;
                    break;
                }

                if (!isClaimed(idx(nx, ny))) {
                    edge = true;
                    break;
                }
            }

            if (edge) {
                border.push_back(SDL_Point{x, y});
            }
        }
    }

    [[nodiscard]] uint8_t getId() const { return id; }
    int &getTroops() { return troops; }
    [[nodiscard]] const int &getTroops() const { return troops; }
    [[nodiscard]] const SDL_Rect &getRect() const { return rect; }

private:
    MapModel &map;

    std::vector<uint32_t> claimed;
    std::vector<SDL_Point> border;

    SDL_Rect rect{0, 0, 0, 0};
    uint8_t id = 0;
    int troops = 0;

    static constexpr int OFFS8[8][2] = {
        {-1, -1}, {0, -1}, {1, -1},
        {-1, 0}, {1, 0},
        {-1, 1}, {0, 1}, {1, 1}
    };
};
