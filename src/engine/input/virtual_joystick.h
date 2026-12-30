#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

class VirtualJoystick {
public:
    explicit VirtualJoystick(float radius) : baseRadius(radius),radius(radius) {}

    void updateLayout(float windowW, float windowH) {
        const float size=std::round(baseRadius*std::min(windowW,windowH)/480.f);
        const float inset=1.5f*size;
        if (active && (centerX!=inset || centerY!=windowH-inset)) release();
        radius=std::max(1.f,size);
        centerX = inset;
        centerY = windowH-inset;
        if (!active) resetPosition();
    }

    // Capture only the pointer that started this gesture. A second finger can jump.
    bool handleEvent(const SDL_Event& event, float windowW, float windowH) {
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            release();
            return false;
        }
        switch (event.type) {
            case SDL_EVENT_FINGER_DOWN:
                if (!active && nearBase(event.tfinger.x * windowW, event.tfinger.y * windowH)) {
                    active = true;
                    touch = true;
                    fingerId = event.tfinger.fingerID;
                    updatePosition(event.tfinger.x * windowW, event.tfinger.y * windowH);
                    return true;
                }
                break;
            case SDL_EVENT_FINGER_MOTION:
                if (active && touch && event.tfinger.fingerID == fingerId) {
                    updatePosition(event.tfinger.x * windowW, event.tfinger.y * windowH);
                    return true;
                }
                break;
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                if (active && touch && event.tfinger.fingerID == fingerId) {
                    release();
                    return true;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.which != SDL_TOUCH_MOUSEID && event.button.button == SDL_BUTTON_LEFT
                    && !active && nearBase(event.button.x, event.button.y)) {
                    active = true;
                    touch = false;
                    updatePosition(event.button.x, event.button.y);
                    return true;
                }
                break;
            case SDL_EVENT_MOUSE_MOTION:
                if (active && !touch && event.motion.which != SDL_TOUCH_MOUSEID) {
                    updatePosition(event.motion.x, event.motion.y);
                    return true;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                if (active && !touch && event.button.which != SDL_TOUCH_MOUSEID
                    && event.button.button == SDL_BUTTON_LEFT) {
                    release();
                    return true;
                }
                break;
            default: break;
        }
        return false;
    }

    bool engaged() const { return active; }
    void cancel() { release(); }

    void getDirection(float& outX, float& outY) const {
        const float dx = currentX - centerX;
        const float dy = currentY - centerY;
        const float distance = std::hypot(dx, dy);
        constexpr float deadZone = 0.12f;
        if (!active || distance < radius * deadZone) {
            outX = outY = 0.0f;
        } else {
            const float amount = (distance / radius - deadZone) / (1.0f - deadZone);
            outX = dx / distance * amount;
            outY = dy / distance * amount;
        }
    }

    void render(SDL_Renderer* renderer) const {
        SDL_FRect baseRect{centerX - radius, centerY - radius, radius * 2.0f, radius * 2.0f};
        SDL_SetRenderDrawColor(renderer, 150, 150, 150, 80);
        SDL_RenderFillRect(renderer, &baseRect);
        const float knobRadius = radius * 0.4f;
        SDL_FRect knobRect{currentX - knobRadius, currentY - knobRadius, knobRadius * 2.0f, knobRadius * 2.0f};
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 180);
        SDL_RenderFillRect(renderer, &knobRect);
    }

private:
    float baseRadius,radius;
    float centerX = 0, centerY = 0;
    float currentX = 0, currentY = 0;
    bool active = false;
    bool touch = false;
    SDL_FingerID fingerId = 0;

    void resetPosition() { currentX = centerX; currentY = centerY; }
    void release() { active = false; resetPosition(); }
    bool nearBase(float x, float y) const {
        return std::hypot(x - centerX, y - centerY) <= radius;
    }
    void updatePosition(float x, float y) {
        const float dx = x - centerX;
        const float dy = y - centerY;
        const float divisor = std::max(1.0f, std::hypot(dx, dy) / radius);
        currentX = centerX + dx / divisor;
        currentY = centerY + dy / divisor;
    }
};
