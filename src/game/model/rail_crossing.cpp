#include "rail_crossing.h"
#include "trade_road.h"
#include "village_economy.h"

namespace {
SDL_FPoint delta(SDL_FPoint a,SDL_FPoint b) { return {a.x-b.x,a.y-b.y}; }
float cross(SDL_FPoint a,SDL_FPoint b) { return a.x*b.y-a.y*b.x; }
}

// Intersect the actual rounded rails, in ground coordinates. Using the
// projected y here would create phantom crossings at different elevations.
void RailCrossing::survey(std::vector<RailCrossing>& result,int road,const TradeRoad& route,
                          std::size_t line,std::span<const Sample> path,int stop) {
    const int last=int(path.size())-1;
    if (last<=2*stop || route.distances.size()!=route.path.points.size()) return;
    const auto ground=[&](int i){return SDL_FPoint{path[i].point.x,path[i].depth};};
    for (std::size_t j=1;j<route.distances.size();++j) {
        const auto a=route.path.points[j-1], b=route.path.points[j], roadStep=delta(b,a);
        for (int i=stop;i<last-stop;++i) {
            const auto p=ground(i), q=ground(i+1);
            if (std::max(p.x,q.x)<std::min(a.x,b.x) || std::min(p.x,q.x)>std::max(a.x,b.x) ||
                std::max(p.y,q.y)<std::min(a.y,b.y) || std::min(p.y,q.y)>std::max(a.y,b.y)) continue;
            const auto railStep=delta(q,p), offset=delta(p,a);
            const float det=cross(roadStep,railStep);
            if (std::abs(det)<.001f) continue;
            const float t=cross(offset,railStep)/det, u=cross(offset,roadStep)/det;
            if (t<0 || t>1 || u<0 || u>1) continue;
            const float distance=std::lerp(route.distances[j-1],route.distances[j],t);
            const float at=i+u;
            if (distance<12 || route.distances.back()-distance<12 || at-stop<36 || last-stop-at<36) continue;
            // A road touching a bend and turning back never needs a crossing.
            const auto centre=SDL_FPoint{p.x+railStep.x*u,p.y+railStep.y*u};
            const int lo=std::max(0,i-12), hi=std::min(last,i+12);
            const auto axis=delta(ground(hi),ground(lo));
            const auto side=[&](float d){return cross(axis,delta(route.at(d),centre));};
            if (side(distance-8)*side(distance+8)>=0) continue;
            auto existing=std::find_if(result.begin(),result.end(),[&](const auto& c){
                return c.road==road && std::abs(c.distance-distance)<12;
            });
            if (existing==result.end()) {
                const auto point=SDL_FPoint{centre.x,std::lerp(path[i].point.y,path[i+1].point.y,u)};
                const auto dir=delta(path[hi].point,path[lo].point);
                result.push_back({road,distance,point,dir,centre.y,{}});
                existing=std::prev(result.end());
            }
            auto& pass=existing->passages;
            if (std::none_of(pass.begin(),pass.end(),[&](const auto& other){return other.line==line;}))
                pass.push_back({line,at/last,(at-stop)/(last-2*stop),.5f*(last-2*stop)});
        }
    }
}

void VillageEconomy::setCrossings(std::vector<RailCrossing> next) {
    // When two stop lines overlap, reserve the entire stretch in one go.
    // Otherwise a trader could wait on the first track for the second gate.
    std::sort(next.begin(),next.end(),[](const auto& a,const auto& b) {
        return a.road==b.road ? a.distance<b.distance : a.road<b.road;
    });
    constexpr float margin=23;
    for (auto first=next.begin();first!=next.end();) {
        auto after=first+1;
        while (after!=next.end() && after->road==first->road && after->distance-(after-1)->distance<=2*margin)
            ++after;
        for (auto it=first;it!=after;++it) {
            it->entry=std::max(1.f,first->distance-margin);
            it->exit=std::min(float(market.merchant(it->road).length)-1,(after-1)->distance+margin);
            const auto prior=std::find_if(crossings.begin(),crossings.end(),[&](const auto& old){
                return old.road==it->road && old.point.x==it->point.x && old.point.y==it->point.y;
            });
            if (prior!=crossings.end()) it->gate=prior->gate;
        }
        first=after;
    }
    crossings=std::move(next);
    waitingAtRail={};
    for (auto& route:routes) route.yieldToTrader=false;
}

void VillageEconomy::updateCrossings(double dt) {
    waitingAtRail={};
    for (auto& route:routes) route.yieldToTrader=false;
    for (auto& crossing:crossings) {
        const int road=crossing.road;
        const auto& trader=market.merchant(road);
        const double at=trader.distance();
        const double ahead=trader.returning() ? at-crossing.exit : crossing.entry-at;
        const bool passing=trader.away() && at>crossing.entry && at<crossing.exit;
        crossing.warning=false;
        for (const auto& pass:crossing.passages) {
            auto& route=routes[pass.line];
            if (!route.active || signals.hidden(pass.line)) continue;
            const float gap=(pass.position-cart(pass.line).position)*pass.length;
            const bool outward=route.firstTrip || route.seconds>=route.period*.40;
            const bool approaching=outward ? gap>0 : gap<0;
            // Short spurs must also have a clear interval at both terminals.
            const float limit=pass.length*(gap>0 ? pass.position : 1-pass.position)-1;
            // The empty cart returns faster than the loaded one. Allow a full
            // simulation step of braking distance at peak speed on either leg.
            const float speed=float(1.2*pass.length/(route.period*(outward ? .5 : .34)));
            const float clearance=std::min(19.f+speed*float(dt),limit);
            const float warning=std::min(limit,clearance+(approaching ? speed*.16f : 0.f));
            if (std::abs(gap)>warning) continue;
            if (passing) {
                // A merchant already on the deck has priority. Keep the
                // physical cart outside without stopping the mine clock.
                if (approaching && std::abs(gap)<=clearance) route.yieldToTrader=true;
            } else crossing.warning=true;
        }
        if (crossing.warning && ahead>=0 && ahead<=trader.speed()*dt && trader.away())
            waitingAtRail[road]=true;
        crossing.gate=std::clamp(crossing.gate+float(dt)*(crossing.warning ? 5.f : -5.f),0.f,1.f);
    }
}
