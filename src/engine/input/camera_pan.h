#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include "engine/view/camera.h"

class CameraPan {
public:
    void handleEvent(const SDL_Event& event, const std::array<SDL_Scancode,4>& keys=
                     {SDL_SCANCODE_W,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D}) {
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
            up=left=down=right=false;
            return;
        }
        if (event.type!=SDL_EVENT_KEY_DOWN && event.type!=SDL_EVENT_KEY_UP) return;
        const bool held=event.type==SDL_EVENT_KEY_DOWN;
        if (held && event.key.repeat) return;
        if (event.key.scancode==keys[0]) up=held;
        if (event.key.scancode==keys[1]) left=held;
        if (event.key.scancode==keys[2]) down=held;
        if (event.key.scancode==keys[3]) right=held;
    }

    bool update(Camera& camera, double dt, unsigned guest=0) const {
        // The map slides opposite to the view, at the same screen speed at every zoom.
        const float x=static_cast<float>((left || (guest&2))-(right || (guest&8)));
        const float y=static_cast<float>((up || (guest&1))-(down || (guest&4)));
        if ((x==0 && y==0) || dt<=0) return false;
        constexpr float pixelsPerSecond=480;
        const float step=pixelsPerSecond*static_cast<float>(std::min(dt,0.1))/std::hypot(x,y);
        camera.offsetX+=x*step;
        camera.offsetY+=y*step;
        return true;
    }

private:
    bool up=false, left=false, down=false, right=false;
};
