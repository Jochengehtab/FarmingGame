#pragma once

#include <array>
#include <limits>
#include <vector>
#include "game/model/tile_model.h"
#include "game/model/strategy_campaign.h"

struct IsoBases {
    struct Placement {
        StrategyCampaign::Kind kind;
        SDL_FPoint foot;
        bool enemy;

        float buildingHalfWidth() const {
            constexpr std::array widths{35.0f, 30.0f, 28.0f, 25.0f};
            return widths[kind];
        }
    };

    std::vector<Placement> buildings, allies;
    std::vector<SDL_FPoint> enemyPosts;

    bool place(TileModel& terrain, SDL_FPoint initial) {
        if (!terrain.fitsSurface(initial,false) || !terrain.canOccupy(initial)) return false;
        const auto center = TileModel::worldToTile(initial.x, initial.y);
        const Point start{static_cast<int>(std::round(center.x)),static_cast<int>(std::round(center.y))};
        constexpr int radius = 22, size = radius * 2 + 1;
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
                const auto biome = terrain.getBiome(next.x,next.y);
                if (biome == Biome::ROCK || TileModel::isWaterBiome(biome)) continue;
                distance[key(next)] = distance[key(queue[i])] + 1;
                queue[count++] = next;
            }
        }
        constexpr std::array<Point,4> footprint{{{0,0},{2,0},{0,2},{2,2}}};
        auto canBuild = [&](Point land) {
            for (int dy=0;dy<3;++dy) {
                for (int dx=0;dx<3;++dx) {
                    const Point p{land.x+dx,land.y+dy};
                    if (!inRange(p) || distance[key(p)]<=0) return false;
                }
            }
            return true;
        };
        // Leave a clear entrance in front of each camp.
        constexpr std::array<Point,8> approaches{{{2,3},{0,3},{3,2},{3,0},{-1,2},{2,-1},{0,-1},{-1,0}}};
        Point friendly{}, enemy{};
        float playerScore = std::numeric_limits<float>::infinity(), enemyScore = playerScore;
        for (int i = 1; i < count; ++i) {
            const Point p = queue[i];
            if (!canBuild(p)) continue;
            const auto world = TileModel::tileToWorld(p.x,p.y);
            const float gap = std::hypot(world.x-initial.x,world.y-initial.y);
            const float score = gap - (world.x - initial.x) * 0.35f;
            if (gap <= 160 && score < playerScore) { friendly=p; playerScore=score; }
        }
        if (!std::isfinite(playerScore)) return false;
        const auto home = TileModel::tileToWorld(friendly.x,friendly.y);
        for (int i = 1; i < count; ++i) {
            const Point p = queue[i];
            if (!canBuild(p)) continue;
            const auto world = TileModel::tileToWorld(p.x,p.y);
            const float gap = std::hypot(world.x-home.x,world.y-home.y);
            if (gap < 230 || gap > 600 || distance[key(p)] > 24) continue;
            const int guardSpots = static_cast<int>(std::count_if(approaches.begin(),approaches.end(),[&](Point d) {
                const Point next{p.x+d.x,p.y+d.y};
                return inRange(next) && distance[key(next)] >= 0;
            }));
            if (guardSpots < 2) continue;
            const float score = std::abs(gap-325) + distance[key(p)]*2 - (world.x-home.x)*0.12f;
            if (score < enemyScore) { enemy=p; enemyScore=score; }
        }
        if (!std::isfinite(enemyScore)) return false;
        buildings.clear();
        allies.clear();
        enemyPosts.clear();
        constexpr std::array kinds{StrategyCampaign::Hall, StrategyCampaign::Workshop, StrategyCampaign::Mine, StrategyCampaign::Tower};
        for (std::size_t i=0;i<kinds.size();++i) {
            const auto d=footprint[i];
            buildings.push_back({kinds[i],TileModel::tileToWorld(friendly.x+d.x,friendly.y+d.y),false});
            buildings.push_back({kinds[i],TileModel::tileToWorld(enemy.x+d.x,enemy.y+d.y),true});
        }
        constexpr std::array roles{StrategyCampaign::Worker, StrategyCampaign::Blade,
                                   StrategyCampaign::Shield, StrategyCampaign::Spark};
        constexpr std::array<Point,8> friendlyPosts{{{0,3},{3,2},{2,-1},{-1,1},{1,2},{2,1},{1,0},{0,1}}};
        for (const auto d : friendlyPosts) {
            const Point p{friendly.x+d.x,friendly.y+d.y};
            if (!inRange(p) || distance[key(p)] <= 0) continue;
            allies.push_back({roles[allies.size()],TileModel::tileToWorld(p.x,p.y),false});
            if (allies.size() == roles.size()) break;
        }
        for (const auto d : approaches) {
            const Point p{enemy.x+d.x,enemy.y+d.y};
            if (inRange(p) && distance[key(p)] >= 0)
                enemyPosts.push_back(TileModel::tileToWorld(p.x,p.y));
            if (enemyPosts.size() == 3) break;
        }
        std::sort(buildings.begin(),buildings.end(),[](const Placement& a,const Placement& b) { return a.foot.y < b.foot.y; });
        return true;
    }
};
