#include <SDL3/SDL.h>
#include <iostream>
#include <cstdint>
#include "world.h"
#include "text.h"
#include "helper.h"
#include "mouse.h"
# include "PerlinNoise.hpp"

int main(int argc, char* argv[])
{
    SDL_Window* window;
    SDL_Renderer* renderer;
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

    World world(renderer);

    Text fpsText(3, SDL_Color{ 255,255,255,255 }, 1, renderer);

    // High-resolution timing for FPS
    Uint64 perfFreq = SDL_GetPerformanceFrequency();
    Uint64 prevCounter = SDL_GetPerformanceCounter();
    double accumTime = 0.0;
    int accumFrames = 0;
    double fpsDisplay = 0.0; // smoothed FPS shown in the overlay
    Mouse mouse(event);

    while (!done) {
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                done = true;
                break;
            case SDL_EVENT_MOUSE_WHEEL: {
                mouse.calculateZoom();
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
                mouse.handleMouseRelease(perfFreq, world);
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

        // Scale the map accodingly
        SDL_FRect zoomedRect = mouse.calculateZoomRect();

        // Compute transform for overlay drawing
        const float zoom = zoomedRect.w / static_cast<float>(MAP_WIDTH);
        const float offX = zoomedRect.x;
        const float offY = zoomedRect.y;

        world.render(zoomedRect, zoom, offX, offY);

        fpsText.drawFPSOverlay(fpsDisplay);

        SDL_RenderPresent(renderer);
    }

    // Clean up
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
