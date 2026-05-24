#include "tile_scene.h"
#include "world_scene.h"

TileScene::TileScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      tileRenderer(renderer, tileModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    ui.addButton("GO BACK", [this] {
        // Switch back to the overworld view
        sceneManager.setScene(std::make_unique<WorldScene>(renderer, sceneManager));
    });

    player = std::make_unique<Player>(renderer);
}

void TileScene::handleEvent(SDL_Event& event) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            mouse.handleTouch(event, static_cast<float>(winW), static_cast<float>(winH));
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            mouse.handleMouseDown(event);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            mouse.calculateMotionOffset(event);
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            mouse.handleMouseRelease(event, SDL_GetPerformanceFrequency());
            break;
        }
        default:
            break;
    }
}

void TileScene::update(const double dt) {
    keyboard.update();
    player->handleInput(keyboard, dt);
    player->update(dt);
}

void TileScene::render(const double fps) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
    ui.render(fps);
    player->render(renderer, camera.zoom, camera.offsetX, camera.offsetY);
}