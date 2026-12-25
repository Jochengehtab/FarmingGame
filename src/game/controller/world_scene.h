#pragma once
#include "scene.h"
#include "engine/view/figure_animations.h"
#include "scene_manager.h"
#include "game/model/world_model.h"
#include "game/view/world_renderer.h"
#include "engine/view/camera.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/ui/ui_manager.h"

class Tutorial;

class WorldScene : public Scene {
public:
    WorldScene(SDL_Renderer* renderer, SceneManager& sceneManager);
    ~WorldScene() override;
    bool handlesEscape() const override { return tutorial!=nullptr; }

    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;
    SDL_FPoint captureFrame(double progress, double dt);

private:
    SDL_Renderer* renderer;
    SceneManager& sceneManager;

    WorldModel worldModel;
    WorldRenderer worldView;

    std::vector<Point> regions;
    Point last{MAP_WIDTH/2,MAP_HEIGHT/2};
    void openRegion(Point point);
    std::unique_ptr<SDL_Texture,decltype(&SDL_DestroyTexture)> pins{
        FigureAnimations::load(renderer,"assets/tactical_pins.png"),SDL_DestroyTexture};
    bool capturing = false;
    Camera camera;
    SDL_Event dummyEvent;
    Mouse mouse;
    Keyboard keyboard;
    UIManager ui;
    std::unique_ptr<Tutorial> tutorial;
};
