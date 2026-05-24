#pragma once
#include <SDL3/SDL.h>
#include <cmath>

class VirtualJoystick {
public:
    VirtualJoystick(float centerX, float centerY, float radius)
        : centerX(centerX), centerY(centerY), radius(radius),
          currentX(centerX), currentY(centerY), active(false), fingerId(0) {}

    void handleEvent(const SDL_Event& event, float windowW, float windowH) {
        // SDL3 touch finger coordinates are normalized between 0.0f and 1.0f
        if (event.type == SDL_EVENT_FINGER_DOWN) {
            float touchX = event.tfinger.x * windowW;
            float touchY = event.tfinger.y * windowH;

            float dx = touchX - centerX;
            float dy = touchY - centerY;

            // Start tracking if the touch begins near the joystick base
            if (std::sqrt(dx * dx + dy * dy) <= radius * 1.5f) {
                active = true;
                fingerId = event.tfinger.fingerID;
                updatePosition(touchX, touchY);
            }
        }
        else if (event.type == SDL_EVENT_FINGER_MOTION && active && event.tfinger.fingerID == fingerId) {
            float touchX = event.tfinger.x * windowW;
            float touchY = event.tfinger.y * windowH;
            updatePosition(touchX, touchY);
        }
        else if ((event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED) && active && event.tfinger.fingerID == fingerId) {
            active = false;
            currentX = centerX;
            currentY = centerY;
        }
    }

    // Returns a direction vector normalized between [-1.0, 1.0]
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

    float centerX, centerY;
    float radius;
    float currentX, currentY;
    bool active;
    SDL_FingerID fingerId;
};