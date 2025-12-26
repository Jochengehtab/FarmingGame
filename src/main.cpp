#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <cstdint>
#include "engine/ui/text.h"
#include "engine/input/mouse.h"
#include "engine/ui/button.h"
#include "game/view/world_renderer.h"

int main([[maybe_unused]] int argc, [[maybe_unused]] char* argv[])  {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Event event;
    bool done = false;

    // Initialize SDL
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return -1;
    }

    // Create a window and renderer
    if (!SDL_CreateWindowAndRenderer("Country", 640, 480, 0, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    WorldModel worldModel;
    WorldRenderer worldView(renderer, worldModel);

    const Text fpsText(3, SDL_Color{255, 255, 255, 255}, 1, renderer);
    // Create Button Text Engine (Bigger font)
    Text btnText(4, SDL_Color{255, 255, 255, 255}, 2, renderer);
    Button startBtn("START GAME", btnText);

    // High-resolution timing for FPS
    const Uint64 perfFreq = SDL_GetPerformanceFrequency();
    Uint64 prevCounter = SDL_GetPerformanceCounter();
    double accumTime = 0.0;
    int accumFrames = 0;
    double fpsDisplay = 0.0; // smoothed FPS shown in the overlay
    Mouse mouse(event);

    while (!done) {
        // Get current window size (in case user resized)
        int winW, winH;
        SDL_GetRenderOutputSize(renderer, &winW, &winH);
        while (SDL_PollEvent(&event)) {
            // Handle Start Button Logic
            if (startBtn.update(event, static_cast<float>(winW), static_cast<float>(winH))) {
                SDL_Log("Game Started!");
            }
            switch (event.type) {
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
                    mouse.calcuateMotionOffset();
                    break;
                }
                case SDL_EVENT_MOUSE_BUTTON_UP: {
                    auto click = mouse.handleMouseRelease(perfFreq);
                    if (click.has_value()) {

                        // TODO make a global helper for this because this appears to be a recurring scheme
                        // Convert screen to world coordinates
                        float mouseZoom = mouse.zoom;

                        int worldX = static_cast<int>((static_cast<float>(click->screenX) - mouse.offsetX) / mouseZoom);
                        int worldY = static_cast<int>((static_cast<float>(click->screenY) - mouse.offsetY) / mouseZoom);

                        worldModel.selectTile(worldX, worldY);
                        worldModel.interactAt(worldX, worldY);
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

        SDL_RenderClear(renderer);

        // Scale the map accordingly
        SDL_FRect zoomedRect = mouse.calculateZoomRect();

        // Compute transform for overlay drawing
        const float zoom = zoomedRect.w / static_cast<float>(MAP_WIDTH);
        const float offX = zoomedRect.x;
        const float offY = zoomedRect.y;

        worldView.render(zoom, offX, offY);

        // Draw the Start Button
        startBtn.render();

        // Game is running, draw UI elements
        fpsText.drawFPSOverlay(fpsDisplay);

        SDL_RenderPresent(renderer);
    }

    // Clean up
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
