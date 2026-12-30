#pragma once
#include <filesystem>
#include <memory>
#include <string_view>
#include "scene.h"
#include "game/model/exploration.h"
#include "game/model/game_settings.h"

class SceneManager {
public:
    // Only the interactive application opts into persistent villages.
    std::filesystem::path villageDirectory;
    // Story progress belongs to its village. LAN and demos opt out.
    enum Chronicle { Disabled, Hidden, Following };
    Chronicle chronicle=Disabled;

    static constexpr std::string_view villageFormat="VILLAGE13", inlandFormat="VILLAGE12",
                                      contourFormat="VILLAGE11", compactFormat="VILLAGE10";
    static bool supportsVillage(std::string_view format) {
        return format==villageFormat || format==inlandFormat || format==contourFormat || format==compactFormat;
    }
    std::filesystem::path villagePath(std::uint64_t id) const {
        return villageDirectory/("village-"+std::to_string(id)+".sav");
    }

    GameSettings settings;
    unsigned guestPan=0; // Physical keys stay local. The second player sends four direction flags.
    unsigned worldSeed=storySeed;
    std::string worldName;
    bool singleMap() const { return !worldName.empty(); }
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

    SoundMask takeSounds() { return activeScene ? activeScene->takeSounds() : 0; }
    float villageNight() const { return activeScene ? activeScene->villageNight() : -1; }
    bool combatMusic() const { return activeScene && activeScene->combatMusic(); }
    bool factoryMusic() const { return activeScene && activeScene->factoryMusic(); }
    float awakeningTime() const { return activeScene ? activeScene->awakeningTime() : -1.f; }
    bool loading() const { return activeScene && activeScene->loading(); }
    bool handlesEscape() const { return activeScene && activeScene->handlesEscape(); }

    void handleEvent(SDL_Event& event) {
        if (activeScene) activeScene->handleEvent(event);
        // The button callback must finish before its owning scene is destroyed.
        if (replacement) activeScene=std::move(replacement);
        else if (returnPending) {
            returnPending = false;
            previousScene->onReturn(std::move(activeScene));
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
