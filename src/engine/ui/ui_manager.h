#pragma once

#include <SDL3/SDL.h>
#include <vector>
#include <memory>
#include <functional>
#include "text.h"
#include "button.h"

class UIManager {
public:
    explicit UIManager(SDL_Renderer* renderer)
        : renderer(renderer), textEngine(3 * uiScale, {255, 255, 255, 255}, 1, renderer) {
    }

    // Add a button dynamically
    void addButton(const std::string& label, const std::function<void()> &callback) {
        auto btn = std::make_unique<Button>(label, textEngine);
        callbacks.push_back(callback);
        buttons.push_back(std::move(btn));
    }

    [[nodiscard]] bool handleEvent(const SDL_Event& event, const int windowW, const int windowH) const {
        bool consumed = false;

        for (size_t i = 0; i < buttons.size(); ++i) {
            if (buttons[i]->update(event, static_cast<float>(windowW), static_cast<float>(windowH))) {
                if (callbacks[i]) callbacks[i]();
                consumed = true;
            }
        }

        return consumed;
    }

    void render(const double fps) {
        // Query the window dimensions to calculate button placements on the fly
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);

        // Position all buttons according to the current screen size before drawing
        for (const auto& btn : buttons) {
            btn->layout(static_cast<float>(winW), static_cast<float>(winH));
        }

        // Draw all buttons
        for (const auto& btn : buttons) {
            btn->render();
        }

        const int oldScale = textEngine.getScale();
        textEngine.setScale(3 * uiScale);
        textEngine.drawFPSOverlay(fps);
        textEngine.setScale(oldScale);
    }

private:
    SDL_Renderer* renderer;
    Text textEngine;
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<std::function<void()>> callbacks;
};