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

    static constexpr std::array alliedRoles{StrategyCampaign::Worker, StrategyCampaign::Blade,
        StrategyCampaign::Shield, StrategyCampaign::Spark, StrategyCampaign::Scout,
        StrategyCampaign::Bee, StrategyCampaign::Dragonfly, StrategyCampaign::Brummfels,
        StrategyCampaign::Strohwick, StrategyCampaign::Kurbio, StrategyCampaign::Knolle,
        StrategyCampaign::Maisglut, StrategyCampaign::Floraquell};
    static constexpr auto squadStart = alliedRoles.size()-StrategyCampaign::squadSize;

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
        constexpr std::array<Point,17> friendlyPosts{{{0,3},{3,2},{2,-1},{-1,1},
            {-1,3},{3,3},{4,1},{1,-2},{2,4},{-2,1},{1,4},{4,2},
            {4,4},{5,1},{1,5},{-2,3},{3,-2}}};
        const auto placeAlly = [&](Point p, bool fallback = false) {
            if (allies.size() == alliedRoles.size() || !inRange(p) || distance[key(p)] <= 0) return;
            const auto foot = TileModel::tileToWorld(p.x,p.y);
            if (!terrain.canOccupy(foot) || !terrain.fitsSurface(foot,false)) return;
            const float spacing = fallback ? 24.0f : 56.0f;
            if (std::hypot(foot.x-initial.x,foot.y-initial.y)<spacing) return;
            for (const auto& building : buildings) {
                // A dry post behind a roof can be invisible and impossible to click.
                if (!fallback && std::abs(foot.x-building.foot.x)<building.buildingHalfWidth()+20 &&
                    foot.y>building.foot.y-70 && foot.y<building.foot.y+35) return;
                if (std::abs(foot.x-building.foot.x)<building.buildingHalfWidth() &&
                    std::abs(foot.y-building.foot.y)<TileModel::structureHalfHeight) return;
            }
            for (const auto& ally : allies)
                if (std::hypot(foot.x-ally.foot.x,foot.y-ally.foot.y)<spacing) return;
            allies.push_back({alliedRoles[allies.size()],foot,false});
        };
        for (const auto d : friendlyPosts) placeAlly({friendly.x+d.x,friendly.y+d.y});
        // Fallback posts remain on the reachable land used to place the camp.
        for (int i=1;i<count && allies.size()<alliedRoles.size();++i) {
            const auto foot=TileModel::tileToWorld(queue[i].x,queue[i].y);
            if (std::hypot(foot.x-home.x,foot.y-home.y)<=230) placeAlly(queue[i]);
        }
        for (int i=1;i<count && allies.size()<alliedRoles.size();++i) placeAlly(queue[i],true);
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
