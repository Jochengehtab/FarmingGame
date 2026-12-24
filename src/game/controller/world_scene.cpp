#include "world_scene.h"
#include "scene_factory.h"
#include "tutorial.h"

std::unique_ptr<Scene> makeWorldScene(SDL_Renderer* renderer, SceneManager& scenes) {
    return std::make_unique<WorldScene>(renderer, scenes);
}

WorldScene::WorldScene(SDL_Renderer* r, SceneManager& sm)
    : renderer(r),
      sceneManager(sm),
      worldView(renderer, worldModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer)
{
    ui.addButton("GO INTO", [this] {
        sceneManager.enterScene(makeTileScene(renderer, sceneManager, worldModel.getSelection()));
    });
    ui.addButton("TUTORIAL", [this] {
        tutorial=std::make_unique<Tutorial>(renderer,worldModel,camera);
    });
}

WorldScene::~WorldScene() = default;

void WorldScene::handleEvent(SDL_Event& event) {
    if (tutorial) {
        if (tutorial->handleEvent(event)) tutorial.reset();
        return;
    }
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
            auto click = mouse.handleMouseRelease(event);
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
    if (tutorial) {
        tutorial->update(dt,worldView);
        return;
    }
    keyboard.update();
    worldView.update(dt);
}

SDL_FPoint WorldScene::captureFrame(double progress, double dt) {
    capturing = true;
    int width, height;
    SDL_GetRenderOutputSize(renderer, &width, &height);
    // Keep the map's logical pixels the same size throughout the pan.
    const float fit = std::max(static_cast<float>(width) / MAP_WIDTH,
                               static_cast<float>(height) / MAP_HEIGHT);
    camera.zoom = std::ceil(1.15f * fit * PIXEL_SIZE) / PIXEL_SIZE;
    const float eased = static_cast<float>(progress * progress * (3.0 - 2.0 * progress));
    camera.offsetX = -(MAP_WIDTH * camera.zoom - width) * (0.15f + 0.7f * eased);
    camera.offsetY = -(MAP_HEIGHT * camera.zoom - height) * (0.35f + 0.3f * eased);
    update(dt);
    return camera.snapCaptureOffset();
}

void WorldScene::render(double fps) {
    if (tutorial) {
        tutorial->render(worldView);
        return;
    }
    worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
    if (!capturing) ui.render(fps);
}
