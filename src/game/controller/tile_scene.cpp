#include "tile_scene.h"
#include "world_scene.h"

TileScene::TileScene(SDL_Renderer* r, SceneManager& sm, const Selection &selection)
    : renderer(r),
      sceneManager(sm),
      tileModel(selection),
      tileRenderer(renderer, tileModel),
      dummyEvent(),
      mouse(camera),
      ui(renderer),
      joystick(80.0f)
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

#if GAME_MOBILE
    joystick.updateLayout(static_cast<float>(winW), static_cast<float>(winH));

    // Swallow the event here: if true, we return early and bypass map drag actions
    if (joystick.handleEvent(event, static_cast<float>(winW), static_cast<float>(winH))) {
        return;
    }
#endif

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

#if GAME_MOBILE
    float joyX, joyY;
    joystick.getDirection(joyX, joyY);
    player->handleJoystick(joyX, joyY, dt);
#endif

    player->update(dt);

    // Detect if player is actively inputting movement
    bool playerIsMoving = false;
    const bool* state = SDL_GetKeyboardState(nullptr);
    if (state[SDL_SCANCODE_W] || state[SDL_SCANCODE_S] ||
        state[SDL_SCANCODE_A] || state[SDL_SCANCODE_D] ||
        state[SDL_SCANCODE_UP] || state[SDL_SCANCODE_DOWN] ||
        state[SDL_SCANCODE_LEFT] || state[SDL_SCANCODE_RIGHT]) {
        playerIsMoving = true;
    }
#if GAME_MOBILE
    if (joyX != 0.0f || joyY != 0.0f) {
        playerIsMoving = true;
    }
#endif

    // If dragging or pinching is active, unlock the camera follow constraints
    if (mouse.isDragging() || mouse.isPinching()) {
        freeCam = true;
    }

    // Re-lock camera back onto player as soon as player inputs movement
    if (playerIsMoving) {
        freeCam = false;
    }

    // Only enforce border constraints if we are not in manual Free Cam mode
    if (!freeCam) {
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);

        // Get the player's active screen coordinates
        const float screenX = (player->getX() * camera.zoom) + camera.offsetX;
        const float screenY = (player->getY() * camera.zoom) + camera.offsetY;

        // Define the border boundary thresholds (10% of screen size)
        const float marginX = static_cast<float>(winW) * 0.10f;
        const float marginY = static_cast<float>(winH) * 0.10f;

        // Adjust camera offsets dynamically only when player hits boundaries
        if (screenX < marginX) {
            camera.offsetX += (marginX - screenX);
        } else if (screenX > static_cast<float>(winW) - marginX) {
            camera.offsetX -= (screenX - (static_cast<float>(winW) - marginX));
        }

        if (screenY < marginY) {
            camera.offsetY += (marginY - screenY);
        } else if (screenY > static_cast<float>(winH) - marginY) {
            camera.offsetY -= (screenY - (static_cast<float>(winH) - marginY));
        }
    }
}

void TileScene::render(const double fps) {
    int winW, winH;
    SDL_GetRenderOutputSize(renderer, &winW, &winH);
    tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
    // Render the joystick overlay directly on top of the world
#if GAME_MOBILE
    joystick.render(renderer);
#endif
    ui.render(fps);
    player->render(renderer, camera.zoom, camera.offsetX, camera.offsetY);
}