#pragma once

#include <SDL3/SDL.h>
#include <iostream>
#include <cstdint>
#include <algorithm>
#include <vector>
#include "map.h"
#include "country.h"
#include "helper.h"


class Mouse
{
public:
    Mouse(SDL_Event& event) : event(event) {}

    void calculateZoom() {
        const float mouseX = event.wheel.mouse_x;
        const float mouseY = event.wheel.mouse_y;

        // Use smooth delta directly (no direction flip needed in SDL3)
        const float steps = event.wheel.y; // positive: zoom in, negative: zoom out

        if (steps == 0.0f) return;

        // World coords under the cursor before zoom
        const float worldX = (mouseX - offsetX) / zoom;
        const float worldY = (mouseY - offsetY) / zoom;

        // Zoom factor per wheel "step"
        const float base = 1.1f;

        // Scale the zoom up
        float newZoom = zoom * std::pow(base, steps);
        newZoom = std::clamp(newZoom, 0.1f, 12.5f);

        // Keep the point under the cursor fixed
        offsetX = mouseX - worldX * newZoom;
        offsetY = mouseY - worldY * newZoom;
        zoom = newZoom;
    }

    void calcuateMotionOffset() {
        if (mouseLeftDown && !dragging) {
            float dx = event.motion.x - pressX;
            float dy = event.motion.y - pressY;

            // Calculate the euclidean distance between the
            // current mouse position and the press position
            if ((dx * dx + dy * dy) >= DRAG_THRESHOLD_PX_SQUARED) {
                dragging = true;
            }
        }

        if (dragging) {
            offsetX += event.motion.xrel;
            offsetY += event.motion.yrel;
        }
    }

    void handleMouseRelease(Uint64 perfFreq, World& world) {
        if (event.button.button != SDL_BUTTON_LEFT || event.button.down) return;

        double heldTime = (SDL_GetPerformanceCounter() - pressCounter) / static_cast<double>(perfFreq);
        float distance = std::hypot(event.button.x - pressX, event.button.y - pressY);

        bool isClick = !dragging &&
            heldTime <= CLICK_TIME_SECONDS &&
            distance < DRAG_THRESHOLD_PX;

        mouseLeftDown = false;
        dragging = false;

        if (!isClick) return;

        int worldX = static_cast<int>((event.button.x - offsetX) / zoom);
        int worldY = static_cast<int>((event.button.y - offsetY) / zoom);


        float screenX = offsetX + worldX * zoom;
        float screenY = offsetY + worldY * zoom;
        
        if (worldX >= 0 && worldY >= 0 && worldX < MAP_WIDTH && worldY < MAP_HEIGHT) {
            int sx = (worldX / pixelSize) * pixelSize;
            int sy = (worldY / pixelSize) * pixelSize;

            world.setSelection(sx, sy);
            world.checkForSpawnPoint();
            world.attack(worldX, worldY);
        }
    }

    void handleMouseDown() {
        if (event.button.button == SDL_BUTTON_LEFT && event.button.down) {
            mouseLeftDown = true;
            dragging = false;
            pressX = event.button.x;
            pressY = event.button.y;
            pressCounter = SDL_GetPerformanceCounter();
        }
    }

    SDL_FRect calculateZoomRect() {
        SDL_FRect dst = {
            offsetX,
            offsetY,
            MAP_WIDTH * zoom,
            MAP_HEIGHT * zoom
        };
        return dst;
    }

    float zoom = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

private:
    SDL_Event& event;
    bool mouseLeftDown = false;
    bool dragging = false;
    float pressX = 0.f, pressY = 0.f;
    Uint64 pressCounter = 0;

    static constexpr float DRAG_THRESHOLD_PX = 6.0f;
    static constexpr float DRAG_THRESHOLD_PX_SQUARED = DRAG_THRESHOLD_PX * DRAG_THRESHOLD_PX;
    static constexpr double CLICK_TIME_SECONDS = 0.25;
};
