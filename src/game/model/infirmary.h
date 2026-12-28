#pragma once

#include <SDL3/SDL.h>
#include <algorithm>

namespace Infirmary {
constexpr float interval=12.f;
constexpr float pulseDuration=.9f;
constexpr int radius(int level) { return 180+4*(level-1); }

// Keep progress per patient. Walking in just before someone else's pulse
// must not grant an instant heal, and healthy units cannot bank treatment.
struct Treatment {
    float progress=0, pulse=0;

    void update(float elapsed,SDL_FPoint hut,int level,bool raid,SDL_FPoint position,
                int& health,int maximum,float hitCooldown) {
        const float dx=position.x-hut.x,dy=position.y-hut.y;
        const float range=radius(level);
        pulse=std::max(0.f,pulse-elapsed);
        if (health<=0 || hitCooldown>0 || dx*dx+dy*dy>range*range) {
            progress=pulse=0;
            return;
        }
        if (health>=maximum) {
            progress=0;
            return;
        }
        progress+=elapsed*(raid ? .5f : 1.f);
        if (progress<interval) return;
        ++health;
        progress=health<maximum ? progress-interval : 0;
        pulse=pulseDuration;
    }
};
}
