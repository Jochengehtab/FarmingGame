#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <utility>
#include "text.h"
#include "game/core/consts.h"

class Button {
public:
    struct EventResult { bool clicked = false; bool consumed = false; };

    Button(std::string label, const Text& textEngine)
        : textEngine(textEngine) {
        padding = 10.0f * uiScale;
        margin = 20.0f * uiScale;
        setLabel(std::move(label));
    }

    void setLabel(std::string value) {
        label = std::move(value);
        int w, h;
        textEngine.measureBlock(this->label, w, h);
        width = static_cast<float>(w) + padding * 2.0f;
        height = static_cast<float>(h) + padding * 2.0f;
    }

    float getHeight() const { return height; }

    void layout(float windowW, float windowH, float verticalOffset = 0.0f) {
        x = windowW - width - margin;
        y = windowH - height - margin - verticalOffset;
    }

    EventResult update(const SDL_Event& event, float windowW, float windowH, float verticalOffset) {
        layout(windowW, windowH, verticalOffset);
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            pressed = Pointer::None;
            return {};
        }
        // SDL synthesizes mouse events for touches; handle each gesture only once.
        if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
            && event.button.which == SDL_TOUCH_MOUSEID) return {};
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT) {
            if (pressed == Pointer::None && isHovered(event.button.x, event.button.y)) {
                pressed = Pointer::Mouse;
                return {false, true};
            }
        } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT
                   && pressed == Pointer::Mouse) {
            pressed = Pointer::None;
            return {isHovered(event.button.x, event.button.y), true};
        } else if (event.type == SDL_EVENT_MOUSE_MOTION && pressed == Pointer::Mouse) {
            return {false, true};
        } else if (event.type == SDL_EVENT_FINGER_DOWN && pressed == Pointer::None) {
            if (isHovered(event.tfinger.x * windowW, event.tfinger.y * windowH)) {
                pressed = Pointer::Touch;
                fingerId = event.tfinger.fingerID;
                return {false, true};
            }
        } else if ((event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED
                    || event.type == SDL_EVENT_FINGER_MOTION)
                   && pressed == Pointer::Touch && event.tfinger.fingerID == fingerId) {
            if (event.type == SDL_EVENT_FINGER_MOTION) return {false, true};
            const bool clicked = event.type == SDL_EVENT_FINGER_UP
                && isHovered(event.tfinger.x * windowW, event.tfinger.y * windowH);
            pressed = Pointer::None;
            return {clicked, true};
        }
        return {};
    }

    void render() const {
        float mx, my;
        const SDL_MouseButtonFlags mouseButtons = SDL_GetMouseState(&mx, &my);
        const bool isPressed = pressed != Pointer::None;
        const bool isDraggingMap = (mouseButtons & SDL_BUTTON_LMASK) && !isPressed;
        const bool hover = !isDraggingMap && isHovered(mx, my);
        const SDL_Color bgCol = isPressed ? SDL_Color{30, 150, 30, 255}
            : hover ? SDL_Color{50, 200, 50, 255} : SDL_Color{0, 0, 0, 200};
        textEngine.drawText(x + padding, y + padding, label, true, bgCol, static_cast<int>(padding));
    }

private:
    enum class Pointer { None, Mouse, Touch };
    std::string label;
    const Text& textEngine;
    float x = 0, y = 0;
    float width = 0, height = 0;
    float padding = 10.0f;
    float margin = 20.0f;
    Pointer pressed = Pointer::None;
    SDL_FingerID fingerId = 0;

    bool isHovered(float mx, float my) const {
        return mx >= x && mx <= x + width && my >= y && my <= y + height;
    }
};
