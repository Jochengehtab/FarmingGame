#include <SDL3/SDL.h>
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include "game/controller/world_scene.h"

uint32_t g_tilesRendered = 0;
uint32_t g_glyphRectsDrawn = 0;

static void require(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s: %s\n", message, SDL_GetError()); std::exit(1); }
}

static void click(SceneManager& scenes, float x, float y, bool touch = false) {
    SDL_Event event{};
    if (touch) {
        event.type = SDL_EVENT_FINGER_DOWN;
        event.tfinger.fingerID = 1;
        event.tfinger.x = x / 640.0f;
        event.tfinger.y = y / 480.0f;
    } else {
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = x;
        event.button.y = y;
    }
    scenes.handleEvent(event);
    event.type = touch ? SDL_EVENT_FINGER_UP : SDL_EVENT_MOUSE_BUTTON_UP;
    scenes.handleEvent(event);
}

int main() {
    // Reproduce nonzero memory from debug allocators instead of relying on a
    // freshly allocated world model accidentally containing a null player pointer.
    alignas(WorldModel) std::byte storage[sizeof(WorldModel)];
    std::fill(std::begin(storage), std::end(storage), std::byte{0xA5});
    auto* model = std::construct_at(reinterpret_cast<WorldModel*>(storage));
    require(model->getPlayer() == nullptr, "World model initializes its player pointer before destruction");
    std::destroy_at(model);

    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    require(SDL_Init(SDL_INIT_VIDEO), "Initialize headless video");
    auto* surface = SDL_CreateSurface(640, 480, SDL_PIXELFORMAT_RGBA32);
    require(surface != nullptr, "Create test surface");
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    require(renderer != nullptr, "Create software renderer");
    {
        SceneManager scenes;
        scenes.setScene(std::make_unique<WorldScene>(renderer, scenes));
        const float buttonX = 640.0f - 20.0f * uiScale - 5.0f;
        const float buttonY = 480.0f - 20.0f * uiScale - 5.0f;
        for (int cycle = 0; cycle < 3; ++cycle) {
            click(scenes, 100.0f + cycle * 40.0f, 100.0f + cycle * 20.0f);
            click(scenes, buttonX, buttonY, cycle == 1);
            scenes.update(1.0 / 60.0);
            g_tilesRendered = 0;
            scenes.render(60);
            require(g_tilesRendered > 0, "GO INTO switches to the playable tile scene");
            click(scenes, buttonX, buttonY, cycle == 1);
            scenes.update(1.0 / 60.0);
            g_tilesRendered = 0;
            scenes.render(60);
            require(g_tilesRendered == 0, "GO BACK safely returns to the world map");
        }
        // Also exercise shutdown while a playable world is open.
        click(scenes, buttonX, buttonY);
        scenes.update(1.0 / 60.0);
    }
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(surface);
    SDL_Quit();
    std::puts("World model destruction, repeated GO INTO/GO BACK, touch and shutdown passed.");
}
