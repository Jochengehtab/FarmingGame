#pragma once

#include <algorithm>
#include <cmath>
#include "engine/view/camera.h"

class CameraPan {
public:
    void handleEvent(const SDL_Event& event) {
        if (event.type==SDL_EVENT_WINDOW_FOCUS_LOST) {
            up=left=down=right=false;
            return;
        }
        if (event.type!=SDL_EVENT_KEY_DOWN && event.type!=SDL_EVENT_KEY_UP) return;
        const bool held=event.type==SDL_EVENT_KEY_DOWN;
        if (held && event.key.repeat) return;
        switch (event.key.scancode) {
            case SDL_SCANCODE_W: up=held; break;
            case SDL_SCANCODE_A: left=held; break;
            case SDL_SCANCODE_S: down=held; break;
            case SDL_SCANCODE_D: right=held; break;
            default: break;
        }
    }

    bool update(Camera& camera, double dt) const {
        // The map slides opposite to the view, at the same screen speed at every zoom.
        const float x=static_cast<float>(left-right), y=static_cast<float>(up-down);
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
