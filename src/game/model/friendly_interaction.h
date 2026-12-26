#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include "game/model/tile_model.h"
#include "game/model/village_roster.h"

// Presentation only. Slots match TileScene's selection bits, with the flower hero at zero.
class FriendlyInteraction {
public:
    static constexpr std::size_t count = VillageRoster::home.size()+1;
    struct Actor {
        SDL_FPoint foot{};
        bool idle = false;
    };
    using Cast = std::array<Actor,count>;
    enum class Kind { Apple, Flight, Greeting, Firefly };
    struct Pair {
        std::size_t first, second;
        Kind kind;
        float seconds = 0;
        bool includes(std::size_t slot) const { return first==slot || second==slot; }
    };
    const std::optional<Pair>& active() const { return current; }

    void interrupt(std::size_t slot) {
        waiting[slot]=0;
        if (current && current->includes(slot)) finish();
    }

    void update(float elapsed, const Cast& cast, TileModel& terrain) {
        for (std::size_t i=0;i<count;++i)
            waiting[i]=cast[i].idle ? waiting[i]+elapsed : 0;
        if (current) {
            auto& pair=*current;
            pair.seconds+=elapsed;
            if (!cast[pair.first].idle || !cast[pair.second].idle || pair.seconds>=duration ||
                !clear(cast[pair.first].foot,cast[pair.second].foot,terrain)) finish();
            return;
        }

        pause-=elapsed;
        if (pause>0) return;
        pause=0.3f; // Limit searches when everyone is scattered.
        // Rotate the activities, inviting the longest-waiting eligible partners first.
        for (std::size_t step=0;step<cycle.size();++step) {
            const auto index=(next+step)%cycle.size();
            const auto kind=cycle[index];
            float best=-1;
            for (std::size_t a=0;a<count;++a) {
                if (waiting[a]<settle) continue;
                for (std::size_t b=a+1;b<count;++b) {
                    // Give new pairings a head start, but never starve an isolated pair.
                    const bool fresh=lastPartner[a]!=b && lastPartner[b]!=a;
                    const float score=waiting[a]+waiting[b]+(fresh ? 30.f : 0.f);
                    if (waiting[b]<settle || score<=best) continue;
                    const bool airA=flying(a), airB=flying(b);
                    if ((kind==Kind::Flight)!=(airA && airB)) continue;
                    if ((kind==Kind::Firefly)!=(airA!=airB)) continue;
                    const auto from=cast[a].foot, to=cast[b].foot;
                    const float dx=std::abs(from.x-to.x);
                    // Leave room between the two hands for the arc of the throw.
                    if (dx<(kind==Kind::Apple ? 56 : 32) || !clear(from,to,terrain)) continue;
                    const bool reverse=kind==Kind::Firefly ? airA : swapLead[index];
                    current=Pair{reverse?b:a,reverse?a:b,kind};
                    best=score;
                }
            }
            if (current) {
                next=(index+1)%cycle.size();
                swapLead[index]=!swapLead[index];
                break;
            }
        }
    }

    static constexpr float duration=3.8f;

private:
    static constexpr float settle=3.5f;
    static constexpr std::array cycle{Kind::Apple,Kind::Flight,Kind::Greeting,Kind::Firefly};
    std::array<bool,cycle.size()> swapLead{};
    std::size_t next=0;
    float pause=settle;
    std::array<float,count> waiting{};
    std::array<std::optional<std::size_t>,count> lastPartner{};
    std::optional<Pair> current;

    void finish() {
        // Leave each participant time for their individual idle animations.
        waiting[current->first]=waiting[current->second]=-7;
        lastPartner[current->first]=current->second;
        lastPartner[current->second]=current->first;
        current.reset();
        pause=4.5f;
    }
    static bool flying(std::size_t slot) {
        return slot && StrategyCampaign::flying(VillageRoster::home[slot-1].kind);
    }
    static bool clear(SDL_FPoint a, SDL_FPoint b, TileModel& terrain) {
        if (std::abs(a.y-b.y)>88 || std::hypot(a.x-b.x,a.y-b.y)>140) return false;
        if (terrain.crossesLedge(a,b)) return false;
        for (int i=0;i<=16;++i) {
            const float t=i/16.f;
            const SDL_FPoint p{std::lerp(a.x,b.x,t),std::lerp(a.y,b.y,t)};
            if (!terrain.canOccupy(p) || terrain.isWaterAt(p)) return false;
        }
        return true;
    }
};
