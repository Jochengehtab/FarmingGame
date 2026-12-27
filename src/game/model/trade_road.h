#pragma once

#include "game/model/mine_route.h"

// Traders share the dry-ground search with the railway, but stop outside both doors.
struct TradeRoad {
    SDL_FPoint stall{};
    MineRoute path;
    std::vector<float> distances;

    SDL_FPoint at(double distance) const {
        if (distances.empty()) return {};
        const auto next=std::upper_bound(distances.begin(),distances.end(),distance);
        if (next==distances.begin()) return path.points.front();
        if (next==distances.end()) return path.points.back();
        const auto j=static_cast<std::size_t>(next-distances.begin());
        const float t=(static_cast<float>(distance)-distances[j-1])/(distances[j]-distances[j-1]);
        const auto a=path.points[j-1], b=path.points[j];
        return {std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
    }

    // A trader already on the road rejoins the closest segment, even when
    // the detour changed the distance from the hall behind them.
    double closestDistance(SDL_FPoint foot) const {
        double best=std::numeric_limits<double>::infinity(), distance=0;
        for (std::size_t j=1;j<path.points.size();++j) {
            const auto a=path.points[j-1], b=path.points[j];
            const double dx=b.x-a.x, dy=b.y-a.y;
            if (!dx && !dy) continue;
            const double t=std::clamp(((foot.x-a.x)*dx+(foot.y-a.y)*dy)/(dx*dx+dy*dy),0.0,1.0);
            const double gap=std::hypot(foot.x-a.x-t*dx,foot.y-a.y-t*dy);
            if (gap<best) {
                best=gap;
                distance=std::lerp(distances[j-1],distances[j],t);
            }
        }
        return distance;
    }

    void measure() {
        distances.clear();
        if (path.points.empty()) return;
        distances.push_back(0);
        for (std::size_t j=1;j<path.points.size();++j) {
            const auto a=path.points[j-1], b=path.points[j];
            distances.push_back(distances.back()+std::hypot(b.x-a.x,b.y-a.y));
        }
    }

    std::optional<SDL_FPoint> obstruction(const IsoBases::Placement& building) const {
        if (path.points.empty()) return {};
        if (building.overlaps(StrategyCampaign::Mine,stall)) return stall;
        for (auto p : path.points)
            if (building.blocksTrader(p)) return p;
        return {};
    }

    bool blocks(const IsoBases::Placement& building) const {
        return obstruction(building).has_value();
    }

    // Reuse the two established doors. Only the path between them may move.
    TradeRoad detour(TileModel& terrain, IsoBases village, const IsoBases::Placement& site,
                     std::span<const TradeRoad> roads, std::span<const MineRoute* const> rails,
                     const MineRoute& newRail) const {
        if (path.points.empty() || site.overlaps(StrategyCampaign::Mine,stall)) return {};
        village.buildings.push_back(site);
        std::vector<const MineRoute*> existing(rails.begin(),rails.end());
        if (!newRail.points.empty()) existing.push_back(&newRail);
        for (const auto& road:roads) {
            if (road.path.points.empty()) continue;
            village.buildings.push_back({StrategyCampaign::Mine,road.stall,false});
            if (&road!=this) existing.push_back(&road.path);
        }
        const auto start=path.points.front();
        TradeRoad replacement;
        replacement.stall=stall;
        replacement.path=MineRoute::plan(terrain,village,{start.x,start.y-16},stall,existing,false,path.points);
        replacement.measure();
        return replacement;
    }

    static std::array<TradeRoad,3> plan(TileModel& terrain, IsoBases village, SDL_FPoint hall,
                                       std::span<const MineRoute* const> rails) {
        constexpr std::array<SDL_FPoint,3> goals{{{-320,96},{320,-96},{32,-288}}};
        constexpr std::array offsets{-24.f,24.f,0.f};
        std::array<TradeRoad,3> roads;
        std::vector<const MineRoute*> existing(rails.begin(),rails.end());
        const auto gap=[](SDL_FPoint a,SDL_FPoint b){return std::hypot(a.x-b.x,a.y-b.y);};
        const auto origin=TileModel::worldToTile(hall.x,hall.y);
        for (std::size_t i=0;i<roads.size();++i) {
            const SDL_FPoint door{hall.x+offsets[i],hall.y};
            const SDL_FPoint ideal{hall.x+goals[i].x,hall.y+goals[i].y};
            std::vector<SDL_FPoint> options;
            for (int y=-16;y<=16;++y) for (int x=-16;x<=16;++x) {
                const auto p=TileModel::tileToWorld(origin.x+x,origin.y+y);
                if (gap(p,hall)<184 || gap(p,door)>500) continue;
                if (std::any_of(village.buildings.begin(),village.buildings.end(),[&](const auto& b) {
                    return gap(p,b.foot)<(b.enemy ? 180 : 106);
                })) continue;
                options.push_back(p);
            }
            std::stable_sort(options.begin(),options.end(),[&](auto a,auto b){return gap(a,ideal)<gap(b,ideal);});
            auto& road=roads[i];
            // A stall close as the crow flies may require a long detour via
            // stairs. Keep the shortest fallback if no nearby site fits.
            const float preferredLength=gap(door,ideal)*1.25f;
            for (auto p : options) {
                // A market stall has the footprint of a small mine.
                const IsoBases::Placement site{StrategyCampaign::Mine,p,false};
                if (!terrain.fitsSurfaceRect(p,32,22) || terrain.coversStairs(p,site.buildingHalfWidth()) ||
                    std::any_of(existing.begin(),existing.end(),[&](auto route){return route->crosses(site);})) continue;
                village.buildings.push_back(site);
                auto path=MineRoute::plan(terrain,village,door,p,existing,false);
                village.buildings.pop_back();
                if (path.points.empty() || (!road.path.points.empty() && path.length>=road.path.length)) continue;
                road.stall=p;
                road.path=std::move(path);
                if (road.path.length<=preferredLength) break;
            }
            if (road.path.points.empty()) continue;
            village.buildings.push_back({StrategyCampaign::Mine,road.stall,false});
            road.measure();
            existing.push_back(&road.path);
        }
        return roads;
    }
};
