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
        : textEngine(3, {255, 255, 255, 255}, 1, renderer) {
    }

    // Add a button dynamically
    void addButton(const std::string& label, const std::function<void()> &callback) {
        // Create a button using our internal text engine
        auto btn = std::make_unique<Button>(label, textEngine);
        
        // Store the callback (what happens when clicked)
        callbacks.push_back(callback);
        buttons.push_back(std::move(btn));
    }

    // Returns TRUE if the UI consumed the event (blocked it from the game world)
    bool handleEvent(const SDL_Event& event, const int windowW, const int windowH) const {
        bool consumed = false;
        
        // Iterate backwards (render top-most first if overlapping)
        for (size_t i = 0; i < buttons.size(); ++i) {
            // Button::update returns true if clicked
            if (buttons[i]->update(event, static_cast<float>(windowW), static_cast<float>(windowH))) {
                if (callbacks[i]) callbacks[i](); // Run the callback
                consumed = true;
            }
            
            // If mouse is HOVERING a button, we also want to consume the event
            // so we don't drag the map while over a button.
            // (You might need to add an isHovered() getter to your Button class)
        }
        
        return consumed;
    }

    void render(const double fps) {
        // 1. Draw all buttons
        for (const auto& btn : buttons) {
            btn->render();
        }

        // 2. Draw FPS (using the same text engine, just changing scale temporarily)
        const int oldScale = textEngine.getScale();
        textEngine.setScale(3);
        textEngine.drawFPSOverlay(fps);
        textEngine.setScale(oldScale); // Restore
    }

private:
    Text textEngine; // Owns the rendering logic
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<std::function<void()>> callbacks;
};