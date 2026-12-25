#pragma once
#include <filesystem>
#include <memory>
#include "scene.h"
#include "game/model/exploration.h"

class SceneManager {
public:
    // Only the interactive application opts into persistent villages.
    std::filesystem::path villageDirectory;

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
        const auto c = selection.selectionColor;
        const auto key = (std::uint64_t{c.r} << 56) | (std::uint64_t{c.g} << 48)
                       | (std::uint64_t{c.b} << 40) | (std::uint64_t{c.a} << 32)
                       | (static_cast<std::uint64_t>(selection.x) << 16)
                       | static_cast<std::uint64_t>(selection.y);
        return explorationByWorld[key];
    }

private:
    std::unordered_map<std::uint64_t, Exploration> explorationByWorld;
    std::unique_ptr<Scene> activeScene;
    std::unique_ptr<Scene> previousScene, replacement;
    bool returnPending = false;
};
