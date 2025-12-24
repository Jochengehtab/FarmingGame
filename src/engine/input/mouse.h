#pragma once

#include <SDL3/SDL.h>
#include <iostream>
#include <algorithm>
#include <unordered_map>
#include <cmath>
#include "src/game/world/map.h"

class Mouse {
public:
    explicit Mouse(SDL_Event &event) : event(event) {
    }

    void calculateZoom() {
        const float mouseX = event.wheel.mouse_x;
        const float mouseY = event.wheel.mouse_y;
        const float steps = event.wheel.y;

        if (steps == 0.0f) return;

        constexpr float base = 1.1f;
        float scaleFactor = std::pow(base, steps);

        applyZoomAtPoint(scaleFactor, mouseX, mouseY);
    }

    void calcuateMotionOffset() {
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
            offsetX += event.motion.xrel;
            offsetY += event.motion.yrel;
        }
    }

    void handleMouseRelease(const Uint64 perfFreq, World &world) {
        if (event.button.button != SDL_BUTTON_LEFT || event.button.down) return;

        const double heldTime = (static_cast<double>(SDL_GetPerformanceCounter()) - static_cast<double>(pressCounter)) /
                                static_cast<double>(perfFreq);
        const float distance = std::hypot(event.button.x - pressX, event.button.y - pressY);

        const bool isClick = !dragging &&
                             heldTime <= CLICK_TIME_SECONDS &&
                             distance < DRAG_THRESHOLD_PX;

        mouseLeftDown = false;
        dragging = false;

        if (!isClick) return;

        const int worldX = static_cast<int>((event.button.x - offsetX) / zoom);
        const int worldY = static_cast<int>((event.button.y - offsetY) / zoom);

        if (worldX >= 0 && worldY >= 0 && worldX < MAP_WIDTH && worldY < MAP_HEIGHT) {
            const int sx = worldX / pixelSize * pixelSize;
            const int sy = worldY / pixelSize * pixelSize;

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

    void handleTouch(const float screenWidth, const float screenHeight) {
        const SDL_FingerID fid = event.tfinger.fingerID;
        const SDL_FPoint currentPos = {event.tfinger.x, event.tfinger.y};

        switch (event.type) {
            case SDL_EVENT_FINGER_DOWN:
                // Store normalized position (0.0 - 1.0)
                fingers[fid] = currentPos;
                break;

            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                // Remove finger when lifted
                fingers.erase(event.tfinger.fingerID);
                // Reset pinch state so we don't jump when putting fingers back down
                isPinching = false;
                break;

            case SDL_EVENT_FINGER_MOTION:
                // Update the moving finger's position
                fingers[fid] = currentPos;

                // We only care about Zoom if exactly 2 fingers are touching
                if (fingers.size() == 2) {
                    auto it = fingers.begin();
                    const SDL_FPoint f1 = it->second;
                    const SDL_FPoint f2 = (++it)->second;

                    // Convert normalized coords to screen pixels
                    const float x1 = f1.x * screenWidth;
                    const float y1 = f1.y * screenHeight;
                    const float x2 = f2.x * screenWidth;
                    const float y2 = f2.y * screenHeight;

                    // Calculate current distance between fingers
                    const float currentDist = std::hypot(x2 - x1, y2 - y1);

                    if (isPinching) {
                        // Calculate the center of the pinch (the anchor point)
                        const float centerX = (x1 + x2) / 2.0f;
                        const float centerY = (y1 + y2) / 2.0f;

                        // Determine zoom ratio based on distance change
                        // If currentDist > lastPinchDist, we are zooming IN
                        const float ratio = currentDist / lastPinchDist;

                        // Apply Zoom
                        applyZoomAtPoint(ratio, centerX, centerY);
                    }

                    // Update state for the next frame
                    lastPinchDist = currentDist;
                    isPinching = true;
                } else {
                    isPinching = false;
                }
                break;
            default: ;
        }
    }

    [[nodiscard]] SDL_FRect calculateZoomRect() const {
        return { offsetX, offsetY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
    }

    float zoom = 1.0f;
    float offsetX = 0.0f;
    float offsetY = 0.0f;

private:

    // Helper to reuse logic between Wheel and Touch
    void applyZoomAtPoint(const float scaleFactor, const float anchorX, const float anchorY) {
        // World coords under the anchor before zoom
        const float worldX = (anchorX - offsetX) / zoom;
        const float worldY = (anchorY - offsetY) / zoom;

        // Apply scale
        float newZoom = zoom * scaleFactor;
        newZoom = std::clamp(newZoom, 0.1f, 12.5f);

        // Update offsets to keep the anchor point fixed
        offsetX = anchorX - worldX * newZoom;
        offsetY = anchorY - worldY * newZoom;
        zoom = newZoom;
    }

    SDL_Event &event;
    bool mouseLeftDown = false;
    bool dragging = false;
    float pressX = 0.f, pressY = 0.f;
    Uint64 pressCounter = 0;

    std::unordered_map<SDL_FingerID, SDL_FPoint> fingers;
    float lastPinchDist = 0.0f;
    bool isPinching = false;

    static constexpr float DRAG_THRESHOLD_PX = 6.0f;
    static constexpr float DRAG_THRESHOLD_PX_SQUARED = DRAG_THRESHOLD_PX * DRAG_THRESHOLD_PX;
    static constexpr double CLICK_TIME_SECONDS = 0.25;
};
