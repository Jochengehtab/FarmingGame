#include "world_scene.h"
#include "tile_scene.h"

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      worldView(renderer, worldModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    ui.addButton("GO INTO", [this] {
        // Push a new TileScene to transition cleanly
        // TODO don't create world over and over again
        sceneManager.setScene(std::make_unique<TileScene>(renderer, sceneManager, worldModel.getSelection()));
    });
}

void WorldScene::handleEvent(SDL_Event& event) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);

    if (ui.handleEvent(event, winW, winH)) {
        return;
    }

    // Let the finger events handle taps and panning.
    if ((event.type == SDL_EVENT_MOUSE_BUTTON_DOWN || event.type == SDL_EVENT_MOUSE_BUTTON_UP)
        && event.button.which == SDL_TOUCH_MOUSEID) return;
    if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.which == SDL_TOUCH_MOUSEID) return;

    switch (event.type) {
        case SDL_EVENT_MOUSE_WHEEL: {
            mouse.calculateZoom(event);
            break;
        }
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_CANCELED: {
            if (const auto tap = mouse.handleTouch(event, static_cast<float>(winW), static_cast<float>(winH))) {
                const auto worldPos = camera.screenToWorld(tap->screenX, tap->screenY);
                worldModel.selectTile(worldPos.x, worldPos.y);
            }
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
            auto click = mouse.handleMouseRelease(event, SDL_GetPerformanceFrequency());
            if (click.has_value()) {
                const Point worldPos = camera.screenToWorld(click->screenX, click->screenY);
                worldModel.selectTile(worldPos.x, worldPos.y);
            }
            break;
        }
        default:
            break;
    }
}

void WorldScene::update(double dt) {
    keyboard.update();
    worldView.update(dt);
}

void WorldScene::render(double fps) {
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    ui.render(fps);
}