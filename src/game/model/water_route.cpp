#include "water_route.h"
#include "tile_model.h"
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace {
constexpr Point steps[]{{1,0},{-1,0},{0,1},{0,-1}};
int key(Point p) { return p.y*TILE_SIZE+p.x; }
Point tile(int id) { return {id%TILE_SIZE,id/TILE_SIZE}; }
SDL_FPoint center(Point p) { return TileModel::tileToWorld(p.x,p.y); }
Point nearest(SDL_FPoint foot) {
    const auto p=TileModel::worldToTile(foot.x,foot.y);
    return {int(std::round(p.x)),int(std::round(p.y))};
}

struct Dock { Point water,land; };

// Prefer a channel with two tiles of hull clearance. A shoal, a map edge
// or a tight bend can still be passed when it is the only way through.
int bankPenalty(TileModel& terrain,Point p) {
    const auto dry=[&](int x,int y) { return !TileModel::isWaterBiome(terrain.getBiome(x,y)); };
    for (auto d:steps)
        if (dry(p.x+d.x,p.y+d.y)) return 5;
    for (auto d:steps)
        if (dry(p.x+2*d.x,p.y+2*d.y) || dry(p.x+d.x-d.y,p.y+d.y+d.x)) return 2;
    return 0;
}

// Search only the clicked side of the bank. In particular, a water click
// cannot silently switch to a different lake on the other side of a ridge.
std::vector<Dock> docks(TileModel& terrain,Point start,bool boarding) {
    const auto first=terrain.getBiome(start.x,start.y);
    if (first==Biome::ROCK) return {};
    const bool wet=TileModel::isWaterBiome(first);
    if (wet && boarding) return {{start,start}};
    std::vector<Dock> result;
    std::vector<Point> queue{start};
    std::unordered_set<int> visited{key(start)};
    int radius=10;
    for (std::size_t i=0;i<queue.size();++i) {
        const auto p=queue[i];
        const int distance=std::abs(p.x-start.x)+std::abs(p.y-start.y);
        if (distance>radius) continue;
        for (auto step:steps) {
            const Point q{p.x+step.x,p.y+step.y};
            const auto biome=terrain.getBiome(q.x,q.y);
            if (biome==Biome::ROCK) continue;
            if (wet!=TileModel::isWaterBiome(biome)) {
                if (terrain.crossesLedge(center(p),center(q))) continue;
                result.push_back(wet ? Dock{p,q} : Dock{q,p});
                // A tap just off the far bank must not also match the
                // departure bank on a narrow river.
                radius=std::min(radius,distance+1);
            } else if (distance<radius && !visited.contains(key(q)) &&
                       (wet || terrain.openStep(p.x,p.y,q.x,q.y,false))) {
                visited.insert(key(q));
                queue.push_back(q);
            }
        }
    }
    return result;
}

// Keep the entire party on a single stretch of dry, reachable shore.
std::vector<SDL_FPoint> unload(TileModel& terrain,Point shore,std::size_t seats,
                               const std::function<bool(SDL_FPoint)>& safe) {
    std::vector<SDL_FPoint> spots;
    std::vector<Point> queue{shore};
    std::unordered_set<int> seen{key(shore)};
    for (std::size_t i=0;i<queue.size();++i) {
        const auto p=queue[i];
        const auto foot=center(p);
        if (safe(foot) && std::none_of(spots.begin(),spots.end(),[&](SDL_FPoint other) {
                return std::abs(other.x-foot.x)<52 && std::abs(other.y-foot.y)<52;
            })) {
            spots.push_back(foot);
            if (spots.size()==seats) return spots;
        }
        for (auto step:steps) {
            const Point q{p.x+step.x,p.y+step.y};
            if (std::abs(q.x-shore.x)+std::abs(q.y-shore.y)>5 || seen.contains(key(q))) continue;
            if (!terrain.openStep(p.x,p.y,q.x,q.y,false)) continue;
            seen.insert(key(q));
            queue.push_back(q);
        }
    }
    return {};
}
}

struct HarbourSearch::Frontier {
    struct Step {
        Point p;
        int cost,score;
        bool operator<(const Step& other) const { return score>other.score; }
    };
    std::priority_queue<Step> pending;
    std::unordered_set<int> seen,plots;
};

bool HarbourSearch::survey(TileModel& terrain,SDL_FPoint post,SDL_FPoint goal,
                           const std::function<bool(SDL_FPoint)>& build) {
    if (done) return false;
    if (!frontier) {
        frontier=std::make_shared<Frontier>();
        frontier->pending.push({nearest(post),0,0});
        frontier->seen.insert(key(nearest(post)));
    }
    auto& s=*frontier;
    const auto target=nearest(goal);
    int probes=0;
    for (int i=0;i<256 && !s.pending.empty() && s.seen.size()<65536;++i) {
        const auto current=s.pending.top();
        s.pending.pop();
        const auto p=current.p;
        for (auto d:steps) {
            const Point q{p.x+d.x,p.y+d.y};
            if (terrain.isWaterAt(center(q))) {
                // Leave the actual bank clear for boarding. Don't let a
                // coastal ridge or the hut itself cut off the approach.
                if (terrain.crossesLedge(center(p),center(q))) continue;
                for (int back:{1,2}) {
                    const Point site{p.x-back*d.x,p.y-back*d.y};
                    const auto foot=center(site);
                    if (terrain.crossesLedge(center(p),foot) || !terrain.clearRay(center(p),foot,false) ||
                        !s.plots.insert(key(site)).second) continue;
                    ++probes;
                    if (build(foot)) {
                        done=true;
                        frontier.reset();
                        return true;
                    }
                }
            } else if (!s.seen.contains(key(q)) && terrain.openStep(p.x,p.y,q.x,q.y,false)) {
                s.seen.insert(key(q));
                const int left=std::abs(q.x-target.x)+std::abs(q.y-target.y);
                s.pending.push({q,current.cost+1,10*(current.cost+1)+9*left});
            }
        }
        if (probes>=8) break;
    }
    if (s.pending.empty() || s.seen.size()>=65536) {
        done=true;
        frontier.reset();
    }
    return false;
}

struct TroopRoute::Search {
    struct Visit { int parent,cost; bool closed=false; };
    struct Candidate {
        int id,score,left;
        bool operator<(const Candidate& other) const {
            return score!=other.score ? score>other.score : left>other.left;
        }
    };
    std::priority_queue<Candidate> pending;
    std::unordered_map<int,Visit> visited;
    int start,best;
    float remaining;
};

SDL_FPoint TroopRoute::next(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget) {
    const auto gap=[](SDL_FPoint a,SDL_FPoint b){return std::hypot(a.x-b.x,a.y-b.y);};
    const auto walk=[&](SDL_FPoint p) {
        return !terrain.crossesLedge(from,p) && terrain.clearRay(from,p,false);
    };
    if (terrain.isWaterAt(from)) return from;
    if (gap(destination,goal)>48) *this={};
    while (!stops.empty() && gap(from,stops.back())<.05f) stops.pop_back();
    if (stops.empty() && !search) {
        if (gap(from,goal)<1600 && walk(goal)) return goal;
        if (stranded) return from;
    }
    if (stops.empty() && (!find(terrain,from,goal,budget,nullptr) || stops.empty())) return from;
    const auto n=stops.size();
    std::size_t count=std::min<std::size_t>(n,18);
    while (count>1 && !walk(stops[n-count])) --count;
    stops.resize(n-count+1);
    return stops.back();
}

bool TroopRoute::planRaid(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget,
                          const WaterRoute::Berth& pier,WaterRoute& trip) {
    if (!find(terrain,from,goal,budget,&pier)) return false;
    while (!stops.empty() && terrain.isWaterAt(stops.back())) {
        trip.channel.push_back(stops.back());
        stops.pop_back();
    }
    if (trip.channel.empty() || stops.empty()) trip.channel.clear();
    else trip.landing={stops.back()};
    return true;
}

bool TroopRoute::find(TileModel& terrain,SDL_FPoint from,SDL_FPoint goal,int& budget,
                      const WaterRoute::Berth* pier) {
    const auto gap=[](SDL_FPoint a,SDL_FPoint b){return std::hypot(a.x-b.x,a.y-b.y);};
    if (!search) {
        destination=goal;
        search=std::make_shared<Search>();
        search->best=search->start=key(nearest(from));
        search->remaining=gap(from,goal);
        search->pending.push({search->start,0,0});
        search->visited.emplace(search->start,Search::Visit{-1,0});
        if (pier) {
            // Price the march to the pier and time to assemble. Each soldier
            // still has to find a real dry path and reach it before departure.
            const auto launch=nearest(pier->water),end=nearest(goal);
            const int cost=20+int(gap(from,pier->shore)*10/36);
            const int left=std::abs(launch.x-end.x)+std::abs(launch.y-end.y);
            search->pending.push({key(launch),cost+4*left,left});
            search->visited.emplace(key(launch),Search::Visit{search->start,cost});
        }
    }
    if (search) {
        // Budget is shared by the whole wave. A copied battle must be able to
        // advance independently while a route is still being calculated.
        if (search.use_count()>1) search=std::make_shared<Search>(*search);
        auto& s=*search;
        const auto end=nearest(destination);
        bool reached=false;
        while (!s.pending.empty() && s.visited.size()<65536) {
            if (budget<=0) return false;
            --budget;
            const int id=s.pending.top().id;
            s.pending.pop();
            auto& current=s.visited.at(id);
            if (current.closed) continue;
            current.closed=true;
            const auto p=tile(id);
            const auto foot=id==s.start ? from : center(p);
            const bool sailing=terrain.isWaterAt(foot);
            const float distance=gap(foot,destination);
            if (!sailing && distance<s.remaining) {
                s.best=id;
                s.remaining=distance;
            }
            if (!sailing && distance<=54 && !terrain.crossesLedge(foot,destination) &&
                terrain.clearRay(foot,destination,false)) {
                s.best=id;
                reached=true;
                break;
            }
            for (auto step:steps) {
                const Point q{p.x+step.x,p.y+step.y};
                const auto biome=terrain.getBiome(q.x,q.y);
                if (biome==Biome::ROCK) continue;
                const bool water=TileModel::isWaterBiome(biome);
                if (water && !sailing) continue;
                int cost=current.cost+(water ? 3 : 10);
                const auto old=s.visited.find(key(q));
                if (old!=s.visited.end() && (old->second.closed || old->second.cost<=cost)) continue;
                if (water) {
                    cost+=bankPenalty(terrain,q);
                    if (old!=s.visited.end() && old->second.cost<=cost) continue;
                }
                if (id==s.start) {
                    if (terrain.crossesLedge(from,center(q)) || !terrain.clearRay(from,center(q),water||sailing))
                        continue;
                } else if (!terrain.openStep(p.x,p.y,q.x,q.y,water||sailing)) continue;
                const int left=std::abs(q.x-end.x)+std::abs(q.y-end.y);
                s.visited[key(q)]={id,cost};
                s.pending.push({key(q),cost+(water ? 4 : pier ? 12 : 16)*left,left});
            }
        }
        // Approaching a closed perimeter lets the siege AI attack its walls.
        if (reached) stops.push_back(destination);
        for (int id=s.best;id!=s.start;id=s.visited.at(id).parent) stops.push_back(center(tile(id)));
        search.reset();
        stranded=stops.empty();
    }
    return true;
}

bool WaterRoute::land(TileModel& terrain,std::size_t seats) {
    if (landing.empty()) return false;
    auto spots=unload(terrain,nearest(landing.front()),seats,[&](SDL_FPoint foot) {
        return !terrain.isWaterAt(foot) && terrain.canOccupy(foot) && !terrain.treeIn(foot,10,6);
    });
    if (spots.empty()) return false;
    landing=std::move(spots);
    return true;
}

std::optional<WaterRoute::Berth> WaterRoute::berth(TileModel& terrain,SDL_FPoint hut) {
    if (terrain.isWaterAt(hut) || terrain.getBiomeAtWorld(hut.x,hut.y)==Biome::ROCK) return {};
    const Point origin=nearest(hut);
    // The foundation itself becomes impassable after construction. Find the
    // same slip from the surrounding terrain before and after a save.
    std::vector<Point> queue{origin};
    std::vector<std::size_t> parent{0};
    std::unordered_set<int> seen{key(origin)};
    for (std::size_t i=0;i<queue.size();++i) {
        const Point p=queue[i];
        for (auto d:steps) {
            const Point q{p.x+d.x,p.y+d.y};
            const auto biome=terrain.getBiome(q.x,q.y);
            if (biome==Biome::ROCK || terrain.crossesLedge(center(p),center(q))) continue;
            if (TileModel::isWaterBiome(biome)) {
                if (!i) continue;
                // Leave hull clearance if there is another tile offshore.
                const Point outer{q.x+d.x,q.y+d.y};
                const auto launch=terrain.isWaterAt(center(outer)) ? outer : q;
                // Crossings need at least two water edges. Reject tiny ponds.
                const auto navigable=[&](Point step) {
                    const Point next{launch.x+step.x,launch.y+step.y};
                    if (!terrain.isWaterAt(center(next))) return false;
                    for (auto turn:steps) {
                        const Point end{next.x+turn.x,next.y+turn.y};
                        if (key(end)!=key(launch) && terrain.isWaterAt(center(end))) return true;
                    }
                    return false;
                };
                if (std::none_of(std::begin(steps),std::end(steps),navigable)) continue;
                Berth berth{center(p),center(launch),{center(q)}};
                for (auto j=i;j;j=parent[j]) berth.walkway.push_back(center(queue[j]));
                berth.walkway.push_back(hut);
                return berth;
            } else if (std::abs(q.x-origin.x)+std::abs(q.y-origin.y)<=3 &&
                       seen.insert(key(q)).second) {
                queue.push_back(q);
                parent.push_back(i);
            }
        }
    }
    return {};
}

bool WaterRoute::canBoard(TileModel& terrain,SDL_FPoint shore,SDL_FPoint unit) {
    const auto start=nearest(shore),goal=nearest(unit);
    constexpr int radius=9;
    if (std::abs(goal.x-start.x)+std::abs(goal.y-start.y)>radius) return false;
    std::vector<Point> queue{start};
    std::unordered_set<int> seen{key(start)};
    for (std::size_t i=0;i<queue.size();++i) {
        const auto p=queue[i];
        if (key(p)==key(goal)) return true;
        for (auto d:steps) {
            const Point q{p.x+d.x,p.y+d.y};
            if (std::abs(q.x-start.x)+std::abs(q.y-start.y)>radius || seen.contains(key(q)) ||
                !terrain.openStep(p.x,p.y,q.x,q.y,false)) continue;
            seen.insert(key(q));
            queue.push_back(q);
        }
    }
    return false;
}

WaterRoute::Result WaterRoute::plan(TileModel& terrain,SDL_FPoint from,SDL_FPoint target,std::size_t seats,
                                    const std::function<bool(SDL_FPoint)>& safe) {
    channel.clear();
    landing.clear();
    const auto starts=docks(terrain,nearest(from),true);
    if (starts.empty()) return NoLaunch;
    const auto goal=nearest(target);
    const auto destinations=docks(terrain,goal,false);
    if (!seats || destinations.empty()) return NoShore;
    std::unordered_multimap<int,Point> banks;
    for (auto dock:destinations) banks.emplace(key(dock.water),dock.land);

    // Every edge joins two water tiles sharing a side. Corner contacts do
    // not connect two bodies of water. Prefer tiles near the chosen coast.
    struct Visit { int parent,steps; };
    struct Candidate {
        int id,steps,score;
        bool operator<(const Candidate& other) const {
            return score!=other.score ? score>other.score : steps<other.steps;
        }
    };
    std::priority_queue<Candidate> pending;
    std::unordered_map<int,Visit> visited;
    const auto offer=[&](Point p,int parent,int distance) {
        const int id=key(p);
        const auto it=visited.find(id);
        if (it!=visited.end() && it->second.steps<=distance) return;
        visited[id]={parent,distance};
        const int left=std::abs(goal.x-p.x)+std::abs(goal.y-p.y);
        pending.push({id,distance,distance+2*left});
    };
    for (auto dock:starts) offer(dock.water,-1,0);
    Result failure=Disconnected;
    // Bound the work on a failed crossing of a large ocean.
    while (!pending.empty() && visited.size()<65536) {
        const auto current=pending.top();
        pending.pop();
        if (visited.at(current.id).steps!=current.steps) continue;
        const auto [begin,end]=banks.equal_range(current.id);
        for (auto bank=begin;bank!=end;++bank) {
            if (current.steps<2) return TooClose;
            landing=unload(terrain,bank->second,seats,safe);
            if (landing.empty()) {
                failure=NoShore;
                continue;
            }
            for (int id=current.id;id!=-1;id=visited.at(id).parent) channel.push_back(center(tile(id)));
            std::reverse(channel.begin(),channel.end());
            return Ready;
        }
        const auto p=tile(current.id);
        for (auto d:steps) {
            const Point q{p.x+d.x,p.y+d.y};
            if (TileModel::isWaterBiome(terrain.getBiome(q.x,q.y))) offer(q,current.id,current.steps+1);
        }
    }
    return failure;
}

SDL_FPoint WaterRoute::sample(float progress) const {
    if (channel.empty()) return {};
    // Round bends between the entry and exit midpoints of a single wet tile.
    const float at=std::clamp(progress,0.f,1.f)*(channel.size()-1);
    const auto i=std::size_t(at+.5f);
    if (channel.size()==1) return channel.front();
    const auto mix=[](SDL_FPoint a,SDL_FPoint b,float f) {
        return SDL_FPoint{std::lerp(a.x,b.x,f),std::lerp(a.y,b.y,f)};
    };
    if (!i) return mix(channel[0],channel[1],at);
    if (i+1==channel.size()) return mix(channel[i-1],channel[i],at-(i-1));
    const auto a=mix(channel[i-1],channel[i],.5f),b=mix(channel[i],channel[i+1],.5f);
    const float t=at-i+.5f;
    return mix(mix(a,channel[i],t),mix(channel[i],b,t),t);
}
