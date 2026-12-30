#pragma once

#include <SDL3/SDL.h>
#include <algorithm>

namespace Display {
inline float controlScale(float width,float height,bool mobile) {
    if (!mobile) return 1.f;
    return std::clamp(std::min(width/480.f,height/360.f),.75f,4.f);
}

// A scene works in native pixels local to the current viewport. Offscreen
// targets (terrain atlases and loading snapshots) have their own viewport.
inline bool size(SDL_Renderer* renderer,int* w,int* h) {
    SDL_Rect view{};
    const bool ok=SDL_GetRenderViewport(renderer,&view);
    *w=view.w;
    *h=view.h;
    return ok && view.w>0 && view.h>0;
}

inline void fitWindow(SDL_Renderer* renderer) {
    // Query in full-window coordinates even after a second rotation.
    SDL_SetRenderViewport(renderer,nullptr);
    SDL_Rect safe{},full{},view{};
    if (SDL_GetRenderViewport(renderer,&full) && SDL_GetRenderSafeArea(renderer,&safe) &&
        SDL_GetRectIntersection(&full,&safe,&view) && !SDL_RectsEqual(&view,&full))
        SDL_SetRenderViewport(renderer,&view);
}

inline bool interruptsTouch(Uint32 type) {
    return type==SDL_EVENT_WINDOW_FOCUS_LOST || type==SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
           type==SDL_EVENT_WINDOW_RESIZED || type==SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED ||
           type==SDL_EVENT_WINDOW_SAFE_AREA_CHANGED;
}

inline bool mapEvent(SDL_Renderer* renderer,SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        if (event.key.scancode==SDL_SCANCODE_AC_BACK) {
            event.key.scancode=SDL_SCANCODE_ESCAPE;
            event.key.key=SDLK_ESCAPE;
        }
        break;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
    case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        fitWindow(renderer);
        break;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
    case SDL_EVENT_MOUSE_WHEEL:
        SDL_ConvertEventToRenderCoordinates(renderer,&event);
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        // Scenes consume normalized finger coordinates. SDL's mouse
        // conversion would turn these into absolute pixels instead.
        SDL_Rect view{};
        int w,h;
        if (!SDL_GetRenderViewport(renderer,&view) || !SDL_GetRenderOutputSize(renderer,&w,&h) ||
            view.w<=0 || view.h<=0) return false;
        if (!view.x && !view.y && view.w==w && view.h==h) break;
        auto& finger=event.tfinger;
        finger.x=(finger.x*w-view.x)/view.w;
        finger.y=(finger.y*h-view.y)/view.h;
        finger.dx*=float(w)/view.w;
        finger.dy*=float(h)/view.h;
        if (finger.x<0 || finger.x>1 || finger.y<0 || finger.y>1) {
            if (event.type==SDL_EVENT_FINGER_DOWN) return false;
            if (event.type==SDL_EVENT_FINGER_UP) event.type=SDL_EVENT_FINGER_CANCELED;
        }
        break;
    }
    }
    return true;
}
}
