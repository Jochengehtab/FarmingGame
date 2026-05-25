#pragma once
#include <SDL3/SDL.h>
#include <cmath>

class VirtualJoystick {
public:
    explicit VirtualJoystick(float radius)
        : radius(radius), centerX(0), centerY(0), currentX(0), currentY(0), active(false), fingerId(0) {}

    // Positions the joystick dynamically in the bottom-left corner of the current window resolution
    void updateLayout(float windowW, float windowH) {
        float margin = 40.0f;
        centerX = margin + radius;
        centerY = windowH - margin - radius;
        if (!active) {
            currentX = centerX;
            currentY = centerY;
        }
    }

    // Returns TRUE if the touch event is consumed by the joystick (blocks map drag)
    bool handleEvent(const SDL_Event& event, float windowW, float windowH) {
        float touchX = 0.0f;
        float touchY = 0.0f;
        bool isTouchAction = false;
        bool isReleaseAction = false;

        // Support both Mobile Touch Events and Desktop Mouse Events for testing
        if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION) {
            touchX = event.tfinger.x * windowW;
            touchY = event.tfinger.y * windowH;
            isTouchAction = true;
            fingerId = event.tfinger.fingerID;
        }
        else if (event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) {
            if (event.tfinger.fingerID == fingerId) {
                isReleaseAction = true;
            }
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_MOTION) {
            touchX = event.button.x;
            touchY = event.button.y;
            isTouchAction = true;
        }
        else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
            isReleaseAction = true;
        }

        if (isTouchAction) {
            float dx = touchX - centerX;
            float dy = touchY - centerY;
            float dist = std::sqrt(dx * dx + dy * dy);

            if (!active) {
                // Activate only if the click/tap starts near the base
                if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    if (dist <= radius * 1.5f) {
                        active = true;
                        updatePosition(touchX, touchY);
                        return true;
                    }
                }
            } else {
                updatePosition(touchX, touchY);
                return true;
            }
        }
        else if (isReleaseAction && active) {
            active = false;
            currentX = centerX;
            currentY = centerY;
            return true;
        }

        return active; // Keep consuming events while active
    }

    void getDirection(float& outX, float& outY) const {
        if (!active) {
            outX = 0.0f;
            outY = 0.0f;
            return;
        }
        float dx = currentX - centerX;
        float dy = currentY - centerY;
        float dist = std::sqrt(dx * dx + dy * dy);
        if (dist == 0.0f) {
            outX = 0.0f;
            outY = 0.0f;
        } else {
            outX = dx / radius;
            outY = dy / radius;
        }
    }

    void render(SDL_Renderer* renderer) const {
        // Draw Outer Joystick Base (Transparent Gray Square)
        SDL_FRect baseRect = { centerX - radius, centerY - radius, radius * 2.0f, radius * 2.0f };
        SDL_SetRenderDrawColor(renderer, 150, 150, 150, 80);
        SDL_RenderFillRect(renderer, &baseRect);

        // Draw Inner Joystick Knob (Solid White Square)
        float knobRadius = radius * 0.4f;
        SDL_FRect knobRect = { currentX - knobRadius, currentY - knobRadius, knobRadius * 2.0f, knobRadius * 2.0f };
        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 180);
        SDL_RenderFillRect(renderer, &knobRect);
    }

private:
    void updatePosition(float touchX, float touchY) {
        float dx = touchX - centerX;
        float dy = touchY - centerY;
        float dist = std::sqrt(dx * dx + dy * dy);

        if (dist <= radius) {
            currentX = touchX;
            currentY = touchY;
        } else {
            currentX = centerX + (dx / dist) * radius;
            currentY = centerY + (dy / dist) * radius;
        }
    }

    float radius;
    float centerX, centerY;
    float currentX, currentY;
    bool active;
    SDL_FingerID fingerId;
};