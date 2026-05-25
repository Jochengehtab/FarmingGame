#pragma once

#include <SDL3/SDL.h>
#include <string>
#include "text.h"

class Button {
public:
    Button(std::string label, const Text &textEngine)
        : label(std::move(label)), textEngine(textEngine) {

        padding = 10.0f * uiScale;
        margin = 20.0f * uiScale;
        int w, h;
        textEngine.measureBlock(this->label, w, h);

        width = static_cast<float>(w) + padding * 2.0f;
        height = static_cast<float>(h) + padding * 2.0f;
    }

    // Positions the button relative to the window edges
    void layout(const float windowW, const float windowH) {
        x = windowW - width - margin;
        y = windowH - height - margin;
    }

    // Returns true if clicked
    bool update(const SDL_Event &event, const float windowW, const float windowH) {
        // Position the button first
        layout(windowW, windowH);

        // Check for Click
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
            if (isHovered(event.button.x, event.button.y)) {
                // User started clicking on the button
                isPressed = true;
            } else {
                // User clicked on the elsewhere
                isPressed = false;
            }
        }

        // Handle Mouse Up
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT) {
            // Check if we are releasing inside the button and we started clicking inside the button
            const bool validClick = isPressed && isHovered(event.button.x, event.button.y);

            // Reset state
            isPressed = false;

            if (validClick) {
                return true;
            }
        }

        return false;
    }

    void render() const {
        float mx, my;
        // Get Mouse State
        const SDL_MouseButtonFlags mouseButtons = SDL_GetMouseState(&mx, &my);

        // Check if we are dragging the mouse
        const bool isDraggingMap = (mouseButtons & SDL_BUTTON_LMASK) && !isPressed;

        // Only highlight if hovering and not dragging
        const bool hover = (isHovered(mx, my) && !isDraggingMap) || (isPressed && isHovered(mx, my));

        SDL_Color bgCol;
        if (isPressed && isHovered(mx, my)) {
            bgCol = {30, 150, 30, 255};
        } else if (hover) {
            bgCol = {50, 200, 50, 255};
        } else {
            bgCol = {0, 0, 0, 200};
        }

        textEngine.drawText(x + padding, y + padding, label, true, bgCol, static_cast<int>(padding));
    }

private:
    std::string label;
    const Text &textEngine;
    float x = 0, y = 0;
    float width = 0, height = 0;
    bool isPressed = false;

    float padding = 10.0f;
    float margin = 20.0f; // Distance from screen edge

    [[nodiscard]] bool isHovered(const float mx, const float my) const {
        return mx >= x && mx <= x + width && my >= y && my <= y + height;
    }
};