#pragma once
#include "game/audio/sound_events.h"
#include <algorithm>
#include <cmath>
#include <optional>

// Feet in the valley's pixel coordinates. Only the falling factory and
// ambient scenery run on a clock. The path is never advanced by a timer.
struct ValleyPath {
    static constexpr float start=26, stairs=190, forest=324, pier=767, landing=805,
                           bank=1020, village=1056, door=1130, end=1192;
    static constexpr float step=34, stroke=22, flightTime=.78f;
    float x=start, lane=0, stride=0, age=0, air=-1, spray=0, greeting=0;
    bool left=false, moving=false, arrived=false;
    struct Target { float x,y; };
    std::optional<Target> target;

    bool descending() const { return x>=stairs && x<forest; }
    bool jumping() const { return air>=0; }
    bool swimming() const { return x>=pier && x<bank && !jumping(); }
    float descent() const { return std::clamp((x-stairs)/(forest-stairs),0.f,1.f); }
    float ground() const {
        if (x<stairs) return 97;
        if (x<forest) return 97+(x-stairs)*.5f;
        if (x<pier) return 164;
        if (x<bank) return 187;
        return std::lerp(187.f,173.f,std::clamp((x-bank)/(village-bank),0.f,1.f));
    }
    float height() const {
        if (!jumping()) return ground()+lane;
        const float t=air/flightTime;
        return std::lerp(164.f,187.f,t)-76*t*(1-t);
    }
    void aim(float px,float py) {
        if (x<=pier && px>=pier && px<landing) px=landing;
        target=Target{std::clamp(px,start,door),py};
    }
    // A held direction takes precedence over a previously tapped destination.
    void update(float dt,int dx,int dy,SoundMask& sounds) {
        if (arrived) return;
        const auto crossed=[&](float at){ return age<at && age+dt>=at; };
        if (crossed(1.68f)) sounds|=cue(Sound::Discharge);
        if (crossed(2.17f)) sounds|=cue(Sound::DarkBeam);
        if (crossed(3.71f) || crossed(5.04f)) sounds|=cue(Sound::Collapse);
        if (crossed(4.55f)) sounds|=cue(Sound::Steam);
        age+=dt;
        spray=std::max(0.f,spray-dt);
        if (dx || dy) target.reset();
        if (jumping()) {
            air+=dt;
            x=std::lerp(pier,landing,std::min(1.f,air/flightTime));
            if (air>=flightTime) {
                air=-1;
                spray=.7f;
                stride=0;
                sounds|=cue(Sound::Splash);
            }
            return;
        }

        const bool wet=swimming();
        const float speed=wet ? stroke : step;
        const float oldX=x,oldLane=lane;
        // Steer vertically in the water. On the stairs the same keys climb or descend.
        if (descending() && !dx) dx=dy;
        const float reach=dt*speed;
        if (target) {
            x+=std::clamp(target->x-x,-reach,reach);
        } else {
            const float distance=wet && dx && dy ? reach*.707107f : reach;
            x=std::clamp(x+dx*distance,start,door);
        }
        if (!wet && oldX<pier && x>=pier) {
            x=pier;
            air=0;
            left=false;
            lane=0;
            sounds|=cue(Sound::Jump);
            return;
        }
        if (wet && x<pier+14) {
            x=pier+14;
            target.reset();
        }
        if (wet!=swimming()) {
            lane=stride=0;
            sounds|=cue(Sound::Splash);
            spray=.7f;
        }
        if (swimming()) {
            const float limit=std::min({14.f,(bank-x)*.6f,(x-pier)*.7f});
            const float turn=target ? std::clamp(target->y-ground()-lane,-reach,reach) :
                                     dy*reach*(dx?.707107f:1.f);
            lane=std::clamp(lane+turn,-limit,limit);
        }
        if (target && std::abs(target->x-x)<.01f) {
            if (!swimming() || std::abs(target->y-height())<.1f || std::abs(lane-oldLane)<.001f)
                target.reset();
        }
        if (oldX!=x) left=x<oldX;
        const float distance=std::hypot(x-oldX,lane-oldLane);
        moving=distance>.0001f;
        if (moving) {
            const float cycle=swimming()?20.f:13.f;
            const float previous=stride;
            stride=std::fmod(stride+distance,cycle*2);
            if (int(previous/cycle)!=int(stride/cycle)) sounds|=cue(swimming()?Sound::Swim:Sound::Step);
        }
        if (x>=door-24) {
            if (greeting==0) sounds|=cue(Sound::Greeting);
            greeting=std::min(1.f,greeting+dt);
        } else greeting=0;
        arrived=x>=door && greeting>=.5f;
    }
};
