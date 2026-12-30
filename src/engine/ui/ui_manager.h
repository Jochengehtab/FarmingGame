#pragma once
#include "engine/ui/display.h"

#include <SDL3/SDL.h>
#include <vector>
#include <memory>
#include <functional>
#include "text.h"
#include "button.h"
#include "game/model/game_settings.h"

class UIManager {
public:
    explicit UIManager(SDL_Renderer* renderer,bool mobile=GameSettings::mobile)
        : renderer(renderer), mobile(mobile), textEngine(3, {255, 255, 255, 255}, 1, renderer) {
    }

    // Add a button dynamically
    void addButton(const std::string& label, const std::function<void()> &callback) {
        auto btn = std::make_unique<Button>(label);
        callbacks.push_back(callback);
        buttons.push_back(std::move(btn));
        lastWidth=-1;
    }

    [[nodiscard]] bool handleEvent(const SDL_Event& event, const int windowW, const int windowH) {
        pointer.update(event,windowW,windowH);
        layout(windowW,windowH);
        for (size_t i = 0; i < buttons.size(); ++i) {
            const auto result = buttons[i]->update(event,windowW,windowH);
            if (result.clicked && callbacks[i]) {
                callbacks[i]();
                return true;
            }
            if (result.consumed) return true;
        }
        return false;
    }

    void render(double fps, float reservedLeft=0) {
        int winW, winH;
        Display::size(renderer, &winW, &winH);
        layout(winW,winH);
        for (const auto& btn : buttons) {
            btn->render(renderer,pointer);
        }

        // The FPS counter is optional. Leave the dock and map title intact.
        const auto value="FPS "+std::to_string(std::max(0,int(std::round(fps))));
        const int x=winW-10-textEngine.measureTextWidth(value);
        if (x>=reservedLeft+8) textEngine.drawText(x,10,value);
    }

private:
    SDL_Renderer* renderer;
    bool mobile;
    Text textEngine;
    ButtonSkin::Pointer pointer;
    std::vector<std::unique_ptr<Button>> buttons;
    std::vector<std::function<void()>> callbacks;
    int lastWidth=-1,lastHeight=-1;

    void layout(int w,int h) {
        if (lastWidth==w && lastHeight==h) return;
        lastWidth=w;
        lastHeight=h;
        const float scale=Display::controlScale(w,h,mobile);
        textEngine.setScale(std::max(1,int(std::round(3*scale))));
        if (buttons.empty()) return;
        const float margin=std::round(20*scale);
        const float gap=std::round(12*scale);
        const float top=std::min(h*.33f,105*scale);
        const float height=std::max(1.f,std::floor(std::min(35*scale,(h-top-margin+gap)/buttons.size()-gap)));
        float bottom=h-margin;
        for (const auto& button:buttons) {
            const float width=std::round(std::min(w*.55f,button->labelWidth(textEngine)+20*scale));
            button->layout({w-margin-width,bottom-height,width,height},textEngine.getScale());
            bottom-=height+gap;
        }
    }
};
