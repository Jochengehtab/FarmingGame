#include "application.h"
#include "world_scene.h"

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

    while (running) {
        const Uint64 now = SDL_GetPerformanceCounter();
        const double dt = static_cast<double>(now - prevCounter) / static_cast<double>(perfFreq);
        prevCounter = now;

        // FPS counter calculations
        accumTime += dt;
        accumFrames++;
        if (accumTime >= 0.5) {
            fpsDisplay = static_cast<double>(accumFrames) / accumTime;
            accumTime = 0.0;
            accumFrames = 0;
        }

        while (SDL_PollEvent(&event)) {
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

        sceneManager.update(dt);

        SDL_RenderClear(renderer);

        // Draw active scene layer
        sceneManager.render(fpsDisplay);

        SDL_RenderPresent(renderer);
    }
}