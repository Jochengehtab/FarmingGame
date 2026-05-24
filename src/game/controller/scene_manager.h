#pragma once
#include <memory>
#include "scene.h"

class SceneManager {
public:
    void setScene(std::unique_ptr<Scene> newScene) {
        activeScene = std::move(newScene);
    }

    void handleEvent(SDL_Event& event) {
        if (activeScene) activeScene->handleEvent(event);
    }

    void update(double dt) {
        if (activeScene) activeScene->update(dt);
    }

    void render(double fps) {
        if (activeScene) activeScene->render(fps);
    }

private:
    std::unique_ptr<Scene> activeScene;
};