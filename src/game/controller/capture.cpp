#include "capture.h"
#include "world_scene.h"
#include "tile_scene.h"

#include <charconv>
#include <string_view>

namespace {
bool parseInt(const char* value, int& result) {
    const std::string_view text(value);
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

bool record(SDL_Renderer* renderer, SDL_Surface* surface, std::string_view id, int frames, SDL_IOStream* output) {
    SceneManager scenes;
    std::unique_ptr<Scene> scene;
    WorldScene* world = nullptr;
    TileScene* tile = nullptr;
    if (id == "world") {
        auto concrete = std::make_unique<WorldScene>(renderer, scenes);
        world = concrete.get();
        scene = std::move(concrete);
    } else {
        auto concrete = std::make_unique<TileScene>(renderer, scenes, Selection{});
        tile = concrete.get();
        if (!tile->prepareCapture(id)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not prepare capture scene");
            return false;
        }
        scene = std::move(concrete);
    }

    for (int frame = 0; frame < frames; ++frame) {
        if (world) world->captureFrame(static_cast<double>(frame) / (frames - 1));
        else tile->captureFrame(frame, frames);
        SDL_SetRenderDrawColor(renderer, 19, 27, 40, 255);
        SDL_RenderClear(renderer);
        scene->render(30.0);
        if (!SDL_RenderPresent(renderer)) return false;
        if (!SDL_LockSurface(surface)) return false;
        bool written = true;
        const auto* pixels = static_cast<const char*>(surface->pixels);
        for (int y = 0; y < surface->h && written; ++y) {
            const size_t bytes = static_cast<size_t>(surface->w) * 4;
            written = SDL_WriteIO(output, pixels + y * surface->pitch, bytes) == bytes;
        }
        SDL_UnlockSurface(surface);
        if (!written) return false;
    }
    return !tile || tile->captureComplete();
}
}

int captureScene(int argc, char* argv[]) {
    int width = 0, height = 0, frames = 0;
    const std::string_view id = argc > 2 ? argv[2] : "";
    if (argc != 7 || (id != "world" && id != "camp" && id != "jump" && id != "swim")
        || !parseInt(argv[3], width) || !parseInt(argv[4], height) || !parseInt(argv[5], frames)
        || width < 320 || width > 1920 || height < 320 || height > 1920 || frames < 90 || frames > 900) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Invalid capture arguments");
        return 2;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    auto* output = SDL_IOFromFile(argv[6], "wb");
    bool success = false;
    if (renderer && output) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        success = record(renderer, surface, id, frames, output);
    }
    if (output && !SDL_CloseIO(output)) success = false;
    if (!success) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Capture failed: %s", SDL_GetError());
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_DestroySurface(surface);
    SDL_Quit();
    return success ? 0 : 1;
}
