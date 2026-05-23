#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdint>
#include "engine/ui/ui_manager.h"
#include "engine/input/mouse.h"
#include "engine/input/keyboard.h"
#include "engine/view/camera.h"
#include "engine/view/idle_animation.h"
#include "game/view/world_renderer.h"
#include "game/view/forest.h"
#include "game/view/tile_renderer.h"

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[])  {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Event event;
    bool done = false;
    bool isZoomedIn = false;

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return -1;
    }

    std::vector<std::string> animPaths = {
        "assets/character0_idle.png",
        "assets/character1_idle.png",
        "assets/character2_idle.png",
        "assets/character3_idle.png"
    };

    // Create a window and renderer
    if (!SDL_CreateWindowAndRenderer("Country", 640, 480, SDL_WINDOW_FULLSCREEN, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    IdleAnimation playerIdle(renderer, animPaths, 0.25);

    WorldModel worldModel;
    WorldRenderer worldView(renderer, worldModel);

    TileModel tileModel;
    TileRenderer tileRenderer(renderer, tileModel);

    UIManager ui(renderer);

    ui.addButton("GO INTO", [&worldModel, &isZoomedIn] {
        SDL_Log("%d", worldModel.getSelection().selectionColor.r);
        SDL_Log("%d", worldModel.getSelection().selectionColor.g);
        SDL_Log("%d", worldModel.getSelection().selectionColor.b);
        SDL_Log("%d", worldModel.getSelection().selectionColor.a);
        isZoomedIn = true;
    });

    float playerX = 100.0f;
    float playerY = 100.0f;
    const float playerSpeed = 20.0f;
    // High-resolution timing for FPS
    const Uint64 perfFreq = SDL_GetPerformanceFrequency();
    Uint64 prevCounter = SDL_GetPerformanceCounter();
    double accumTime = 0.0;
    int accumFrames = 0;
    double fpsDisplay = 0.0; // smoothed FPS shown in the overlay

    Camera camera;
    Mouse mouse(event, camera);
    Keyboard keyboard;

    while (!done) {
        // Get current window size (in case user resized)
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);

        while (SDL_PollEvent(&event)) {
            // If the UI consumes the event (button clicked or hovered),
            // we 'continue' to skip the game world logic below.
            if (ui.handleEvent(event, winW, winH)) {
                continue;
            }

            switch (event.type) {
                case SDL_EVENT_KEY_DOWN: {
                    if (event.key.key == SDLK_ESCAPE) {
                        done = true;
                    }
                    break;
                }
                case SDL_EVENT_QUIT:
                    done = true;
                    break;
                case SDL_EVENT_MOUSE_WHEEL: {
                    mouse.calculateZoom();
                    break;
                }
                case SDL_EVENT_FINGER_DOWN:
                case SDL_EVENT_FINGER_UP:
                case SDL_EVENT_FINGER_MOTION:
                case SDL_EVENT_FINGER_CANCELED: {
                    mouse.handleTouch(static_cast<float>(winW), static_cast<float>(winH));
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                    mouse.handleMouseDown();
                    break;
                }
                case SDL_EVENT_MOUSE_MOTION: {
                    mouse.calculateMotionOffset();
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    auto click = mouse.handleMouseRelease(perfFreq);
                    if (click.has_value()) {
                        const Point worldPos = camera.screenToWorld(click->screenX, click->screenY);

                        worldModel.selectTile(worldPos.x, worldPos.y);
                        worldModel.interactAt(worldPos.x, worldPos.y);
                    }
                    break;
                }
                default:
                    break;
            }
        }

        const Uint64 now = SDL_GetPerformanceCounter();
        const double dt = static_cast<double>(now - prevCounter) / static_cast<double>(perfFreq);
        prevCounter = now;
        accumTime += dt;
        accumFrames += 1;
        if (accumTime >= 0.5) {
            fpsDisplay = static_cast<double>(accumFrames) / accumTime;
            accumTime = 0.0;
            accumFrames = 0;
        }

        // Update keyboard state
        keyboard.update();
        if (keyboard.isKeyPressed(SDL_SCANCODE_W)) playerY -= playerSpeed * dt;
        if (keyboard.isKeyPressed(SDL_SCANCODE_S)) playerY += playerSpeed * dt;
        if (keyboard.isKeyPressed(SDL_SCANCODE_A)) playerX -= playerSpeed * dt;
        if (keyboard.isKeyPressed(SDL_SCANCODE_D)) playerX += playerSpeed * dt;

        // Update animation
        playerIdle.update(dt);
        
        SDL_RenderClear(renderer);

        if (isZoomedIn) {
            tileRenderer.render(camera.zoom, camera.offsetX, camera.offsetY, winW, winH);
        } else {
            worldView.render(camera.zoom, camera.offsetX, camera.offsetY);
        }

        // Render the animation (x, y, scale)
        playerIdle.render(renderer, playerX, playerY, 2.0f);
        ui.render(fpsDisplay);

        SDL_RenderPresent(renderer);
    }

    // Clean up
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
