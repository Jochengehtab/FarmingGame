#pragma once
#include "scene.h"
#include "scene_manager.h"
#include "game/model/tile_model.h"
#include "game/view/tile_renderer.h"
#include "game/model/entities/player.h"
#include "engine/view/camera.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/input/virtual_joystick.h"
#include "engine/ui/ui_manager.h"

// The joystick should only show on mobile platforms so we define this macro
#if defined(__ANDROID__) || defined(__IPHONEOS__) || defined(TARGET_OS_IPHONE)
#define GAME_MOBILE 1
#else
#define GAME_MOBILE 0
#endif

class TileScene : public Scene {
public:
    TileScene(SDL_Renderer* renderer, SceneManager& sceneManager, const Selection &selection);
    ~TileScene() override = default;

    void handleEvent(SDL_Event& event) override;
    void update(double dt) override;
    void render(double fps) override;

private:
    SDL_Renderer* renderer;
    SceneManager& sceneManager;
    std::unique_ptr<Player> player;

    TileModel tileModel;
    TileRenderer tileRenderer;

    bool freeCam = false;

    Camera camera;
    SDL_Event dummyEvent;
    Mouse mouse;
    Keyboard keyboard;
    UIManager ui;
    VirtualJoystick joystick;
};