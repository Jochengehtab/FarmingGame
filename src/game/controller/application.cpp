#include "application.h"
#include "world_scene.h"
#include <cstdio> // For std::snprintf
#include <algorithm> // For std::max

// Global debug counters that can be accessed anywhere in the project via extern
uint32_t g_tilesRendered = 0;
uint32_t g_glyphRectsDrawn = 0;

Application::Application()
    : window(nullptr),
      renderer(nullptr),
      running(false),
      perfFreq(SDL_GetPerformanceFrequency()),
      prevCounter(SDL_GetPerformanceCounter()),
      accumTime(0.0),
      accumFrames(0),
      fpsDisplay(0.0)
{}

Application::~Application() {
    // Scene textures must be released before their renderer.
    sceneManager.setScene(nullptr);
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    SDL_Quit();
}

bool Application::init() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("SDL_Init failed: %s", SDL_GetError());
        return false;
    }

    if (!SDL_CreateWindowAndRenderer("Farming Game", 640, 480, SDL_WINDOW_FULLSCREEN, &window, &renderer)) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "SDL_CreateWindowAndRenderer failed: %s", SDL_GetError());
        return false;
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    // Boot default scene
    sceneManager.setScene(std::make_unique<WorldScene>(renderer, sceneManager));

    running = true;
    return true;
}

void Application::run() {
    SDL_Event event;

    // Standard scale 2 text using original white color parameters to keep styling consistent
    Text debugText(2, {255, 255, 255, 255}, 1, renderer);

    // Timing accumulators
    double eventAccum = 0.0;
    double updateAccum = 0.0;
    double renderAccum = 0.0;
    double frameAccum = 0.0;

    // Peak frame spike monitoring
    double maxFrameMs = 0.0;
    double maxFrameDisplay = 0.0;

    // Event tracking metrics
    uint32_t eventCountAccum = 0;
    double eventCountDisplay = 0.0;

    // Buffered metric values to show on-screen
    double eventDisplay = 0.0;
    double updateDisplay = 0.0;
    double renderDisplay = 0.0;
    double frameDisplay = 0.0;

    while (running) {
        const Uint64 frameStart = SDL_GetPerformanceCounter();
        const Uint64 now = frameStart;
        const double dt = static_cast<double>(now - prevCounter) / static_cast<double>(perfFreq);
        prevCounter = now;

        // FPS and averages calculation window
        accumTime += dt;
        accumFrames++;
        if (accumTime >= 0.5) {
            fpsDisplay = static_cast<double>(accumFrames) / accumTime;

            // Compute averages in milliseconds
            eventDisplay = (eventAccum / accumFrames) * 1000.0;
            updateDisplay = (updateAccum / accumFrames) * 1000.0;
            renderDisplay = (renderAccum / accumFrames) * 1000.0;
            frameDisplay = (frameAccum / accumFrames) * 1000.0;

            maxFrameDisplay = maxFrameMs;
            eventCountDisplay = static_cast<double>(eventCountAccum) / accumFrames;

            // Reset accumulators
            accumTime = 0.0;
            accumFrames = 0;
            eventAccum = 0.0;
            updateAccum = 0.0;
            renderAccum = 0.0;
            frameAccum = 0.0;
            maxFrameMs = 0.0;
            eventCountAccum = 0;
        }

        // Measure event loop performance and event counts
        const Uint64 startEvents = SDL_GetPerformanceCounter();
        while (SDL_PollEvent(&event)) {
            eventCountAccum++;
            // Global exit conditions
            if (event.type == SDL_EVENT_QUIT) {
                running = false;
            }
            if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE) {
                running = false;
            }

            // Delegate all other events to the active scene
            sceneManager.handleEvent(event);
        }
        const Uint64 endEvents = SDL_GetPerformanceCounter();
        eventAccum += static_cast<double>(endEvents - startEvents) / static_cast<double>(perfFreq);

        // Measure update step performance
        const Uint64 startUpdate = SDL_GetPerformanceCounter();
        sceneManager.update(dt);
        const Uint64 endUpdate = SDL_GetPerformanceCounter();
        updateAccum += static_cast<double>(endUpdate - startUpdate) / static_cast<double>(perfFreq);

        // Measure rendering block performance (includes scene rendering and presenting)
        const Uint64 startRender = SDL_GetPerformanceCounter();
        SDL_RenderClear(renderer);

        // Draw active scene layer
        sceneManager.render(fpsDisplay);

        // Render HUD overlay using original white and black configuration
        char buf[128];
        float drawY = 10.0f;
        float drawX = 10.0f;

        std::snprintf(buf, sizeof(buf), "FPS: %.1f", fpsDisplay);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        std::snprintf(buf, sizeof(buf), "Frame Time: %.2f ms (Max: %.2f ms)", frameDisplay, maxFrameDisplay);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        std::snprintf(buf, sizeof(buf), "Events: %.2f ms (%.1f ev/f)", eventDisplay, eventCountDisplay);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        std::snprintf(buf, sizeof(buf), "Update: %.2f ms", updateDisplay);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        std::snprintf(buf, sizeof(buf), "Render: %.2f ms", renderDisplay);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        // Displays current complexity values
        std::snprintf(buf, sizeof(buf), "Rendered Tiles: %u", g_tilesRendered);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);
        drawY += static_cast<float>(debugText.lineHeight() + 6);

        std::snprintf(buf, sizeof(buf), "Font Rectangles: %u", g_glyphRectsDrawn);
        debugText.drawText(drawX, drawY, buf, true, {0, 0, 0, 160}, 4);

        SDL_RenderPresent(renderer);

        const Uint64 endRender = SDL_GetPerformanceCounter();
        renderAccum += static_cast<double>(endRender - startRender) / static_cast<double>(perfFreq);

        // Record overall latency and monitor frame spikes
        const Uint64 frameEnd = SDL_GetPerformanceCounter();
        const double currentFrameTime = static_cast<double>(frameEnd - frameStart) / static_cast<double>(perfFreq);
        frameAccum += currentFrameTime;

        const double currentFrameMs = currentFrameTime * 1000.0;
        if (currentFrameMs > maxFrameMs) {
            maxFrameMs = currentFrameMs;
        }

        // Reset the debug counters for the upcoming frame
        g_tilesRendered = 0;
        g_glyphRectsDrawn = 0;
    }
}