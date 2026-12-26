#pragma once
#include <filesystem>
#include <memory>
#include "scene.h"
#include "game/model/exploration.h"
#include "game/model/game_settings.h"

class SceneManager {
public:
    // Only the interactive application opts into persistent villages.
    std::filesystem::path villageDirectory;
    GameSettings settings;
    unsigned guestPan=0; // Physical keys stay local. The second player sends four direction flags.
    unsigned worldSeed=123545;
    bool menuEnabled=false, menuRequested=false;

    void setScene(std::unique_ptr<Scene> newScene) {
        previousScene.reset();
        returnPending = false;
        activeScene = std::move(newScene);
    }

    void enterScene(std::unique_ptr<Scene> newScene) {
        previousScene = std::move(activeScene);
        activeScene = std::move(newScene);
    }

    void replaceAfterEvent(std::unique_ptr<Scene> scene) {
        replacement=std::move(scene);
    }

    bool returnToPreviousAfterEvent() {
        returnPending = previousScene != nullptr;
        return returnPending;
    }

    bool loading() const { return activeScene && activeScene->loading(); }
    bool handlesEscape() const { return activeScene && activeScene->handlesEscape(); }

    void handleEvent(SDL_Event& event) {
        if (activeScene) activeScene->handleEvent(event);
        // The button callback must finish before its owning scene is destroyed.
        if (replacement) activeScene=std::move(replacement);
        else if (returnPending) {
            returnPending = false;
            activeScene = std::move(previousScene);
        }
    }

    void update(double dt) {
        if (activeScene) activeScene->update(dt);
    }

    void render(double fps) {
        if (activeScene) activeScene->render(fps);
    }

    Exploration& explorationFor(const Selection& selection) {
        return explorationByWorld[selection.regionId()];
    }

private:
    std::unordered_map<std::uint64_t, Exploration> explorationByWorld;
    std::unique_ptr<Scene> activeScene;
    std::unique_ptr<Scene> previousScene, replacement;
    bool returnPending = false;
};
