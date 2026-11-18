#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <unordered_map>
#include <cmath>
#include <optional>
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

    void calculateZoom(SDL_Event &event) const {
        const float mouseX = event.wheel.mouse_x;
        const float mouseY = event.wheel.mouse_y;
        const float steps = event.wheel.y;

        if (steps == 0.0f) return;

        constexpr float base = 1.1f;
        const float scaleFactor = std::pow(base, steps);

        applyZoomAtPoint(scaleFactor, mouseX, mouseY);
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

    [[nodiscard]] std::optional<ClickEvent> handleMouseRelease(SDL_Event &event, const Uint64 perfFreq) {
        if (event.button.button != SDL_BUTTON_LEFT || event.button.down) return std::nullopt;

        const double heldTime = (static_cast<double>(SDL_GetPerformanceCounter() - pressCounter)) / static_cast<double>(perfFreq);
        const float distance = std::hypot(event.button.x - pressX, event.button.y - pressY);

        const bool isClick = !dragging && heldTime <= CLICK_TIME_SECONDS && distance < DRAG_THRESHOLD_PX;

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
            pressCounter = SDL_GetPerformanceCounter();
        }
    }

    std::optional<ClickEvent> handleTouch(SDL_Event &event, const float screenWidth, const float screenHeight) {
        const SDL_FingerID fid = event.tfinger.fingerID;
        const SDL_FPoint currentPos = {event.tfinger.x, event.tfinger.y};

        switch (event.type) {
            case SDL_EVENT_FINGER_DOWN:
                // Store normalized position (0.0 - 1.0)
                if (fingers.empty()) tap = Tap{fid, currentPos, SDL_GetTicks()};
                else tap.reset();
                fingers[fid] = currentPos;
                break;

            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED: {
                const bool clicked = event.type == SDL_EVENT_FINGER_UP && tap && tap->finger == fid
                    && SDL_GetTicks() - tap->startTime <= static_cast<Uint64>(CLICK_TIME_SECONDS * 1000)
                    && std::hypot((currentPos.x - tap->start.x) * screenWidth,
                                  (currentPos.y - tap->start.y) * screenHeight) < DRAG_THRESHOLD_PX;
                tap.reset();
                // Remove finger when lifted
                fingers.erase(fid);
                // Reset pinch state so we don't jump when putting fingers back down
                pinching = false;
                if (fingers.empty()) {
                    dragging = false;
                }
                if (clicked) return ClickEvent{static_cast<int>(currentPos.x * screenWidth),
                                               static_cast<int>(currentPos.y * screenHeight), true};
                break;
            }
            case SDL_EVENT_FINGER_MOTION: {
                auto itFinger = fingers.find(fid);
                if (itFinger == fingers.end()) {
                    fingers[fid] = currentPos;
                    break;
                }
                if (tap && std::hypot((currentPos.x - tap->start.x) * screenWidth,
                                      (currentPos.y - tap->start.y) * screenHeight) >= DRAG_THRESHOLD_PX)
                    tap.reset();
                const SDL_FPoint oldPos = itFinger->second;
                fingers[fid] = currentPos;

                // Support single-finger touch dragging (Panning on Mobile)
                if (fingers.size() == 1 && !pinching) {
                    const float dx = (currentPos.x - oldPos.x) * screenWidth;
                    const float dy = (currentPos.y - oldPos.y) * screenHeight;

                    camera.offsetX += dx;
                    camera.offsetY += dy;
                    dragging = true;
                }
                else if (fingers.size() == 2) {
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

                    if (pinching) {
                        // Calculate the center of the pinch (the anchor point)
                        const float centerX = (x1 + x2) / 2.0f;
                        const float centerY = (y1 + y2) / 2.0f;

                        // Determine zoom ratio based on distance change
                        // If currentDist > lastPinchDist, we are zooming IN
                        const float ratio = currentDist / lastPinchDist;

                        applyZoomAtPoint(ratio, centerX, centerY);
                    }

                    // Update state for the next frame
                    lastPinchDist = currentDist;
                    pinching = true;
                } else {
                    pinching = false;
                }
                break;
            }
            default: ;
        }
        return std::nullopt;
    }

private:
    struct Tap { SDL_FingerID finger; SDL_FPoint start; Uint64 startTime; };
    std::optional<Tap> tap;
    // Helper to reuse logic between Wheel and Touch
    void applyZoomAtPoint(const float scaleFactor, const float anchorX, const float anchorY) const {
        // World coords under the anchor before zoom
        const float worldX = (anchorX - camera.offsetX) / camera.zoom;
        const float worldY = (anchorY - camera.offsetY) / camera.zoom;

        // Apply scale
        float newZoom = camera.zoom * scaleFactor;
        newZoom = std::clamp(newZoom, 0.1f, 12.5f);

        // Update offsets to keep the anchor point fixed
        camera.offsetX = anchorX - worldX * newZoom;
        camera.offsetY = anchorY - worldY * newZoom;
        camera.zoom = newZoom;
    }

    Camera &camera;

    bool mouseLeftDown = false;
    bool dragging = false;
    float pressX = 0.f, pressY = 0.f;
    Uint64 pressCounter = 0;

    std::unordered_map<SDL_FingerID, SDL_FPoint> fingers;
    float lastPinchDist = 0.0f;
    bool pinching = false;

    static constexpr float DRAG_THRESHOLD_PX = 6.0f;
    static constexpr float DRAG_THRESHOLD_PX_SQUARED = DRAG_THRESHOLD_PX * DRAG_THRESHOLD_PX;
    static constexpr double CLICK_TIME_SECONDS = 0.25;
};