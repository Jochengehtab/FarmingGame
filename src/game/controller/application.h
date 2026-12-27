#pragma once
#include <SDL3/SDL.h>
#include "scene_manager.h"

class GameMusic;

class Application {
public:
    Application();
    ~Application();

    bool init();
    void run();

private:
    SDL_Window* window;
    SDL_Renderer* renderer;
    bool running;

    SceneManager sceneManager;
    std::unique_ptr<GameMusic> music;

    // High-resolution timing
    const Uint64 perfFreq;
    Uint64 prevCounter;
    double accumTime;
    int accumFrames;
    double fpsDisplay;
};
