#include "rail_traffic.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {
double inverseTravel(double position) {
    if (position <= 0) return 0;
    if (position >= 1) return 1;
    double lo = 0, hi = 1;
    for (int i=0; i<32; ++i) {
        const double mid = (lo + hi) / 2;
        if (RailTraffic::travel(mid) < position) lo = mid;
        else hi = mid;
    }
    return (lo + hi) / 2;
}

float squared(SDL_FPoint a, SDL_FPoint b) {
    const float x=a.x-b.x, y=a.y-b.y;
    return x*x+y*y;
}
}

void RailTraffic::append(Path path) {
    const auto line=lanes.size();
    lanes.emplace_back().path=std::move(path);
    connect(line);
    for (std::size_t old=0;old<line;++old) {
        if (lanes[old].path.carts.size()<2 || lanes[line].path.carts.size()<2) continue;
        findBlocks(old,line);
    }
}

void RailTraffic::connect(std::size_t line) {
    const auto& path=lanes[line].path;
    if (path.turnout<0 || path.parentLine>=line || path.track.empty()) return;
    const auto& trunk=lanes[path.parentLine].path.track;
    if (trunk.size()<2) return;
    const auto nearest=[](const auto& points,SDL_FPoint point) {
        return static_cast<int>(std::min_element(points.begin(),points.end(),[&](auto a,auto b){
            return squared(a,point)<squared(b,point);
        })-points.begin());
    };
    // Place the lamp on the outside of the through rail, clear of the frog.
    const int at=nearest(trunk,path.track[path.turnout]);
    const int end=static_cast<int>(trunk.size())-1;
    const auto p=trunk[at], a=trunk[std::max(0,at-5)], b=trunk[std::min(end,at+5)];
    const float dx=b.x-a.x,dy=b.y-a.y;
    const auto incoming=path.track[std::max(0,path.turnout-9)];
    const float side=dx*(incoming.y-p.y)-dy*(incoming.x-p.x)>0 ? -1.f : 1.f;
    const float scale=side*13.f/std::max(.01f,std::hypot(dx,dy));
    Junction next{p,{p.x-scale*dy,p.y+scale*dx},
                  {path.parentLine,float(at)/end},{line,float(path.turnout)/(path.track.size()-1)},{}};
    const auto include=[&](Junction& joint,std::size_t other) {
        const auto& track=lanes[other].path.track;
        if (track.size()<2) return;
        const int i=nearest(track,joint.point);
        if (squared(track[i],joint.point)<36)
            joint.journeys.push_back({other,float(i)/(track.size()-1)});
    };
    for (auto& joint : switches) include(joint,line);
    for (std::size_t i=0;i<=line;++i) include(next,i);
    switches.push_back(std::move(next));
}

void RailTraffic::findBlocks(std::size_t a, std::size_t b) {
    const auto& x=lanes[a].path.carts;
    const auto& y=lanes[b].path.carts;
    // The largest loaded tub spans 29 by 24 pixels. Include wheel overhang,
    // the sampling interval and a little braking clearance on both sides.
    int first=-1, from=static_cast<int>(y.size()), to=-1;
    for (int i=0;i<=static_cast<int>(x.size());++i) {
        bool close=false;
        if (i<static_cast<int>(x.size())) {
            for (int j=0;j<static_cast<int>(y.size());++j) {
                if (std::abs(x[i].x-y[j].x)>36 || std::abs(x[i].y-y[j].y)>31) continue;
                close=true;
                from=std::min(from,j);
                to=std::max(to,j);
            }
        }
        if (close) {
            if (first<0) first=i;
        } else if (first>=0) {
            addBlock(a,first,i-1);
            addBlock(b,from,to);
            claimed.push_back(Claim::Free);
            first=to=-1;
            from=static_cast<int>(y.size());
        }
    }
}

void RailTraffic::addBlock(std::size_t line, int first, int last) {
    auto& lane=lanes[line];
    const double extent=static_cast<double>(lane.path.carts.size()-1);
    const Link link{claimed.size(),inverseTravel((first-1)/extent),inverseTravel((last+1)/extent)};
    Block next{link.start,link.end,{link}};
    // Overlapping approaches must be reserved together. No wagon can hold
    // one switch while waiting inside the next one.
    const double active=lane.block<0 ? -1 : lane.blocks[lane.block].start;
    // Reserve every approach to a shared terminal in one request. Keep
    // the actual start so the return trip can release past the last switch.
    if (!lane.blocks.empty() && (link.end==1 || lane.blocks.back().end==1)) {
        next.start=std::min(next.start,lane.blocks.front().start);
        next.end=1;
    }
    auto it=lane.blocks.begin();
    while (it!=lane.blocks.end() && it->end<next.start) ++it;
    while (it!=lane.blocks.end() && it->start<=next.end) {
        next.start=std::min(next.start,it->start);
        next.end=std::max(next.end,it->end);
        next.links.insert(next.links.end(),it->links.begin(),it->links.end());
        it=lane.blocks.erase(it);
    }
    lane.blocks.insert(it,std::move(next));
    // A new connection can extend a live block or shift its index.
    if (active>=0) {
        lane.block=0;
        while (lane.blocks[lane.block].end<active) ++lane.block;
    }
}

void RailTraffic::begin() {
    requests.clear();
    std::fill(claimed.begin(),claimed.end(),Claim::Free);
}

void RailTraffic::approach(std::size_t line, double seconds, double period, bool firstTrip, bool enabled, double extraStop) {
    if (line>=lanes.size()) return;
    auto& lane=lanes[line];
    const double t=seconds/period;
    lane.next=std::numeric_limits<double>::infinity();
    lane.sheltered=false;
    lane.inside=false;
    int block=-1;
    if (enabled && !lane.blocks.empty()) {
        lane.next=period-seconds;
        const double depart=departure(firstTrip);
        constexpr double epsilon=1e-9;
        const bool returning=!firstTrip && t<.40;
        lane.progress=std::clamp(returning ? (.40-t)/.34 : (t-depart)/(1-depart),0.,1.);
        for (int i=0;i<static_cast<int>(lane.blocks.size());++i) {
            const auto& zone=lane.blocks[i];
            const auto interval=[&](double enter, double exit) {
                if (t+epsilon<enter) lane.next=std::min(lane.next,enter*period-seconds);
                else if (t+epsilon<exit) {
                    block=i;
                    lane.inside=returning ? (enter==0 || t>enter+epsilon) : t>std::max(enter,depart)+epsilon;
                    lane.next=std::min(lane.next,exit*period-seconds);
                }
            };
            // Keep the approach locked while unloading, through the reversal.
            if (!firstTrip) interval(zone.end==1 ? 0 : unloading+.34*(1-zone.end),unloading+.34*(1-zone.start));
            // Ask for the common depot after the first scoop. A loading
            // cart keeps its ticket but cannot preempt a moving cart.
            const double request=zone.end==1 ? depart-loading*2/3 : depart+(1-depart)*zone.start;
            interval(request,depart+(1-depart)*zone.end);
            // If tracks overlap even at the mine, use its interior as the
            // siding during loading. Release before requesting a fresh trip.
            if (zone.start==0 && t>=0 && t+epsilon<depart && (firstTrip || t+epsilon>=.40)) lane.sheltered=true;
        }
        // Every upcoming switch event follows the end of unloading.
        lane.next+=extraStop;
    }
    if (block<0) {
        lane.ticket=0;
        lane.granted=false;
    } else {
        if (!lane.ticket) lane.ticket=++serial;
        if (block!=lane.block) lane.granted=false;
        if (lane.inside)
            for (const auto& link : lane.blocks[block].links)
                if (link.contains(lane.progress)) claimed[link.id]=Claim::Occupied;
        requests.push_back(line);
    }
    lane.block=block;
}

double RailTraffic::resolve(double remaining) {
    // A new connection can join two formerly independent reservations.
    // Yield to the cart physically on the crossing, even if it arrived later.
    for (auto line : requests) {
        auto& lane=lanes[line];
        const auto& links=lane.blocks[lane.block].links;
        lane.yield=lane.inside && std::any_of(links.begin(),links.end(),[&](const Link& link) {
            return claimed[link.id]==Claim::Occupied && !link.contains(lane.progress);
        });
    }
    std::fill(claimed.begin(),claimed.end(),Claim::Free);
    // Existing users clear first, then the oldest waiter. A queued request
    // also holds its place against newer arrivals at a multi-way junction.
    std::sort(requests.begin(),requests.end(),[&](auto a, auto b) {
        const auto& x=lanes[a];
        const auto& y=lanes[b];
        if (x.inside!=y.inside) return x.inside;
        if (x.yield!=y.yield) return !x.yield;
        if (x.granted!=y.granted) return x.granted;
        return x.ticket<y.ticket;
    });
    for (auto line : requests) {
        auto& lane=lanes[line];
        const auto& links=lane.blocks[lane.block].links;
        lane.granted=std::none_of(links.begin(),links.end(),[&](const Link& link){
            return claimed[link.id]!=Claim::Free;
        });
        if (!lane.granted) {
            // A waiting tub is visible at its mine unless the tracks
            // overlap there or a pre-existing conflict needs the siding.
            lane.sheltered=(lane.progress<=1e-8 && lane.blocks[lane.block].start==0) || (lane.inside &&
                std::any_of(links.begin(),links.end(),[&](const Link& link) {
                    return claimed[link.id]==Claim::Occupied && link.contains(lane.progress);
                }));
        }
        for (const auto& link : links)
            if (claimed[link.id]==Claim::Free) claimed[link.id]=lane.granted ? Claim::Occupied : Claim::Queued;
    }
    for (const auto& lane : lanes)
        if (lane.block<0 || lane.granted) remaining=std::min(remaining,lane.next);
    return remaining;
}

bool RailTraffic::waiting(std::size_t line) const {
    return line<lanes.size() && lanes[line].block>=0 && !lanes[line].granted;
}

bool RailTraffic::hidden(std::size_t line) const {
    return line<lanes.size() && lanes[line].sheltered;
}

bool RailTraffic::controls(const Passage& branch) const {
    const auto& lane=lanes[branch.line];
    if (lane.block<0) return false;
    const auto& block=lane.blocks[lane.block];
    return branch.progress>=travel(block.start) && branch.progress<=travel(block.end);
}
