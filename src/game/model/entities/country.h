#pragma once

#include "game/model/map_model.h"
#include "game/core/consts.h"
#include "game/core/types.h"

class Country {
public:
    Country(MapModel &map, const Rect rect, const uint8_t id, const int initialTroops)
        : map(map), rect(rect), id(id), troops(initialTroops) {
        // 1 if (x,y) is owned by this country.
        claimed.assign(MAP_WIDTH * MAP_HEIGHT, 0);
    }

    void claim(const int x, const int y, const int width, const int height) {
        const int xEnd = x + width;
        const int yEnd = y + height;

        rect = Rect{x, y, width, height};

        for (int yy = y; yy < yEnd; ++yy) {
            for (int xx = x; xx < xEnd; ++xx) {
                if (!isClaimed(idx(xx, yy))) {
                    //map.setOwner(xx, yy, id);
                    addClaimed(xx, yy);
                }
            }
        }
    }

    void removeOldClaim() {
        const int xEnd = rect.x + rect.w;
        const int yEnd = rect.y + rect.h;

        for (int yy = rect.y; yy < yEnd; ++yy) {
            for (int xx = rect.x; xx < xEnd; ++xx) {
                if (isClaimed(idx(xx, yy))) {
                    //map.removeOwner(xx, yy);
                    removeClaimed(xx, yy);
                }
            }
        }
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


    [[nodiscard]] uint8_t getId() const { return id; }
    int &getTroops() { return troops; }
    [[nodiscard]] const int &getTroops() const { return troops; }
    [[nodiscard]] const Rect &getRect() const { return rect; }

private:
    MapModel &map;

    std::vector<uint32_t> claimed;

    Rect rect{0, 0, 0, 0};
    uint8_t id = 0;
    int troops = 0;
};
