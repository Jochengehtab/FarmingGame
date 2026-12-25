#include "rail_traffic.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <numbers>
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
    for (std::size_t old=0;old<line;++old) {
        if (lanes[old].path.carts.size()<2 || lanes[line].path.carts.size()<2) continue;
        findSwitches(old,line);
        findBlocks(old,line);
    }
}

void RailTraffic::findSwitches(std::size_t a, std::size_t b) {
    const auto& left=lanes[a].path.track;
    const auto& right=lanes[b].path.track;
    struct Contact { int i=-1, j=-1; float distance=0; };
    const auto place=[&](Contact hit, bool diverging=false) {
        const auto x=left[hit.i], y=right[hit.j];
        const SDL_FPoint center{(x.x+y.x)/2,(x.y+y.y)/2};
        auto joint=std::find_if(switches.begin(),switches.end(),[&](const Junction& s){
            return squared(s.point,center)<18*18;
        });
        if (joint==switches.end()) {
            switches.push_back({center,{}});
            joint=std::prev(switches.end());
        }
        const auto arm=[&](std::size_t line,int at) {
            for (const auto& branch : joint->branches) if (branch.line==line) return;
            const auto& track=lanes[line].path.track;
            const int last=static_cast<int>(track.size())-1;
            const auto p=track[std::max(0,at-(diverging ? 2 : 5))];
            const auto q=track[std::min(last,at+(diverging ? 5 : 2))];
            joint->branches.push_back({line,float(at)/last,
                std::atan2(q.y-p.y,q.x-p.x)*180.f/std::numbers::pi_v<float>});
        };
        arm(a,hit.i);
        arm(b,hit.j);
    };
    // A diamond crossing has one contact. Shared track has a turnout at
    // either end, except for the common dead end inside the barracks.
    Contact first, best, last;
    const auto finish=[&] {
        if (first.i<0) return;
        const bool commonStart=first.i<=1 && first.j<=1;
        const bool commonEnd=last.i+2>=static_cast<int>(left.size()) && last.j+2>=static_cast<int>(right.size());
        if (!commonStart && !commonEnd && last.i-first.i<=6) place(best);
        else {
            if (!commonStart) place(first);
            if (!commonEnd) place(last,true);
        }
        first={};
    };
    for (int i=0;i<static_cast<int>(left.size());++i) {
        Contact nearHit{i,-1,12.25f};
        for (int j=0;j<static_cast<int>(right.size());++j) {
            const float distance=squared(left[i],right[j]);
            if (distance<nearHit.distance) nearHit={i,j,distance};
        }
        if (nearHit.j<0) {
            finish();
            continue;
        }
        if (first.i<0) first=best=nearHit;
        if (nearHit.distance<best.distance) best=nearHit;
        last=nearHit;
    }
    finish();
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

void RailTraffic::approach(std::size_t line, double seconds, double period, bool firstTrip, bool enabled) {
    if (line>=lanes.size()) return;
    auto& lane=lanes[line];
    const double t=seconds/period;
    lane.next=std::numeric_limits<double>::infinity();
    lane.sheltered=false;
    lane.inside=false;
    int block=-1;
    if (enabled && !lane.blocks.empty()) {
        lane.next=period-seconds;
        const double depart=firstTrip ? .10 : .50;
        constexpr double epsilon=1e-9;
        lane.progress=std::clamp(t+epsilon>=depart ? (t-depart)/(1-depart) : (.40-t)/.34,0.,1.);
        for (int i=0;i<static_cast<int>(lane.blocks.size());++i) {
            const auto& zone=lane.blocks[i];
            const auto interval=[&](double enter, double exit) {
                if (t+epsilon<enter) lane.next=std::min(lane.next,enter*period-seconds);
                else if (t+epsilon<exit) {
                    block=i;
                    lane.inside=t>enter+epsilon || (enter==0 && !firstTrip);
                    lane.next=std::min(lane.next,exit*period-seconds);
                }
            };
            // Keep the approach locked while unloading, through the reversal.
            if (!firstTrip) interval(zone.end==1 ? 0 : .06+.34*(1-zone.end),.06+.34*(1-zone.start));
            interval(depart+(1-depart)*zone.start,depart+(1-depart)*zone.end);
            // If tracks overlap even at the mine, use its interior as the
            // siding during loading. Release before requesting a fresh trip.
            if (zone.start==0 && t>=0 && t+epsilon<depart && (firstTrip || t+epsilon>=.40)) lane.sheltered=true;
        }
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
            // Building during a trip can extend the block around a stopped
            // cart. Keep it visible unless it is at the mine or a pre-existing
            // overlap (e.g. from an old save) needs the siding.
            lane.sheltered=lane.progress<=1e-8 || (lane.inside &&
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

bool RailTraffic::controls(const Branch& branch) const {
    const auto& lane=lanes[branch.line];
    if (lane.block<0) return false;
    const auto& block=lane.blocks[lane.block];
    return branch.progress>=travel(block.start) && branch.progress<=travel(block.end);
}
