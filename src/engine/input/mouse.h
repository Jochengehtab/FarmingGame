#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <unordered_map>
#include <cmath>
#include <optional>
#include <iterator>
#include "game/core/types.h"
#include "engine/view/camera.h"

class Mouse {
public:
    explicit Mouse(Camera &camera)
        : camera(camera) {
    }

    // Public getters to allow scenes to query active camera manipulation states
    [[nodiscard]] bool isDragging() const { return dragging; }
    [[nodiscard]] bool isPinching() const { return pinching; }

    void calculateZoom(SDL_Event &event, float minimumZoom) const {
        const float mouseX = event.wheel.mouse_x;
        const float mouseY = event.wheel.mouse_y;
        const float steps = event.wheel.y;

        if (steps == 0.0f) return;

        constexpr float base = 1.1f;
        const float scaleFactor = std::pow(base, steps);

        camera.zoomAt(std::clamp(camera.zoom * scaleFactor, minimumZoom, Camera::maxZoom), mouseX, mouseY);
    }

    void calculateMotionOffset(SDL_Event &event) {
        // If the UI consumed the MOUSE_BUTTON_UP event, our internal state gets stuck.
        // event.motion.state contains the hardware state. If the left button is physically
        // NOT down, we must reset our variables to prevent "sticky" dragging.
        if ((event.motion.state & SDL_BUTTON_LMASK) == 0) {
            mouseLeftDown = false;
            dragging = false;
            return;
        }

        if (mouseLeftDown && !dragging) {
            const float dx = event.motion.x - pressX;
            const float dy = event.motion.y - pressY;

            // Calculate the Euclidean distance between the
            // current mouse position and the press position
            if (dx * dx + dy * dy >= DRAG_THRESHOLD_PX_SQUARED) {
                dragging = true;
            }
        }

        if (dragging) {
            camera.offsetX += event.motion.xrel;
            camera.offsetY += event.motion.yrel;
        }
    }

    [[nodiscard]] std::optional<ClickEvent> handleMouseRelease(SDL_Event &event) {
        if (event.button.button != SDL_BUTTON_LEFT || event.button.down) return std::nullopt;

        const float distance = std::hypot(event.button.x - pressX, event.button.y - pressY);

        const bool isClick = mouseLeftDown && !dragging && distance < DRAG_THRESHOLD_PX;

        mouseLeftDown = false;
        dragging = false;

        if (isClick) {
            return ClickEvent{ static_cast<int>(event.button.x), static_cast<int>(event.button.y), false };
        }
        return std::nullopt;
    }

    void handleMouseDown(SDL_Event &event) {
        if (event.button.button == SDL_BUTTON_LEFT && event.button.down) {
            mouseLeftDown = true;
            dragging = false;
            pressX = event.button.x;
            pressY = event.button.y;
        }
    }

    void cancelTouch() {
        fingers.clear();
        tap.reset();
        dragging=pinching=false;
    }

    bool hasTouches() const { return !fingers.empty(); }

    static float touchSlop(float width,float height) {
        return std::clamp(std::min(width,height)/48.f,8.f,36.f);
    }

    std::optional<ClickEvent> handleTouch(const SDL_Event& event,float width,float height,float minimumZoom) {
        const auto id=event.tfinger.fingerID;
        const SDL_FPoint point{event.tfinger.x*width,event.tfinger.y*height};
        if (event.type==SDL_EVENT_FINGER_DOWN) {
            if (fingers.empty()) tap=Tap{id,point,SDL_GetTicks()};
            else tap.reset();
            fingers[id]=point;
            pinching=fingers.size()==2;
            return {};
        }
        // A gesture begun on a control, or cancelled during rotation, cannot
        // turn into a map drag when the finger crosses into the play area.
        auto current=fingers.find(id);
        if (current==fingers.end()) return {};
        const bool stationary=tap && tap->finger==id &&
            std::hypot(point.x-tap->start.x,point.y-tap->start.y)<touchSlop(width,height);
        if (event.type==SDL_EVENT_FINGER_UP || event.type==SDL_EVENT_FINGER_CANCELED) {
            const bool clicked=event.type==SDL_EVENT_FINGER_UP && stationary && SDL_GetTicks()-tap->startTime<=450;
            tap.reset();
            fingers.erase(current);
            pinching=fingers.size()==2;
            if (fingers.empty()) dragging=false;
            if (clicked) return ClickEvent{int(point.x),int(point.y),true};
            return {};
        }
        if (event.type!=SDL_EVENT_FINGER_MOTION || stationary) return {};
        tap.reset();
        const auto old=current->second;
        current->second=point;
        if (fingers.size()==1) {
            camera.offsetX+=point.x-old.x;
            camera.offsetY+=point.y-old.y;
            dragging=true;
        } else if (pinching) {
            // Start with the distance at finger-down so even a short pinch zooms.
            const auto other=(current==fingers.begin() ? std::next(current) : fingers.begin())->second;
            const float before=std::hypot(other.x-old.x,other.y-old.y);
            const float after=std::hypot(other.x-point.x,other.y-point.y);
            if (before>0) camera.zoomAt(std::clamp(camera.zoom*after/before,minimumZoom,Camera::maxZoom),
                                        (other.x+old.x)*.5f,(other.y+old.y)*.5f);
            camera.offsetX+=(point.x-old.x)*.5f;
            camera.offsetY+=(point.y-old.y)*.5f;
        }
        return {};
    }

private:
    struct Tap { SDL_FingerID finger; SDL_FPoint start; Uint64 startTime; };
    std::optional<Tap> tap;
    Camera &camera;

    bool mouseLeftDown = false;
    bool dragging = false;
    float pressX = 0.f, pressY = 0.f;

    std::unordered_map<SDL_FingerID, SDL_FPoint> fingers;
    bool pinching = false;

    static constexpr float DRAG_THRESHOLD_PX = 6.0f;
    static constexpr float DRAG_THRESHOLD_PX_SQUARED = DRAG_THRESHOLD_PX * DRAG_THRESHOLD_PX;
};
