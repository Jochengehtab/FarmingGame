#include "capture.h"
#include "world_scene.h"
#include "tile_scene.h"

#include <charconv>
#include <cstring>
#include <vector>
#include <string_view>

namespace {
bool parseInt(const char* value, int& result) {
    const std::string_view text(value);
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size();
}

// Blend only the subpixel camera translation, after all scene layers have
// been rendered together. The one-pixel overscan prevents exposed edges.
bool writeFrame(SDL_Surface* surface, SDL_FPoint fraction, std::vector<Uint8>& frame, SDL_IOStream* output) {
    if (!SDL_LockSurface(surface)) return false;
    const int rowBytes = (surface->w - 2) * 4;
    const int rows = surface->h - 2;
    const auto* pixels = static_cast<const Uint8*>(surface->pixels);
    const int fx = static_cast<int>(std::round(fraction.x * 256.0f));
    const int fy = static_cast<int>(std::round(fraction.y * 256.0f));
    for (int y = 0; y < rows; ++y) {
        const auto* upper = pixels + y * surface->pitch;
        const auto* lower = upper + surface->pitch;
        auto* destination = frame.data() + static_cast<size_t>(y) * rowBytes;
        if (fx == 0 && fy == 0) {
            std::memcpy(destination, lower + 4, rowBytes);
            continue;
        }
        for (int x = 0; x < rowBytes; ++x) {
            const int a = upper[x] * fx + upper[x + 4] * (256 - fx);
            const int b = lower[x] * fx + lower[x + 4] * (256 - fx);
            destination[x] = static_cast<Uint8>((a * fy + b * (256 - fy) + 32768) >> 16);
        }
    }
    SDL_UnlockSurface(surface);
    return SDL_WriteIO(output, frame.data(), frame.size()) == frame.size();
}

bool record(SDL_Renderer* renderer, SDL_Surface* surface, std::string_view id, int frames, int fps, SDL_IOStream* output) {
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
        if (!tile->prepareCapture(id, fps)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Could not prepare capture scene");
            return false;
        }
        scene = std::move(concrete);
    }

    std::vector<Uint8> pixels(static_cast<size_t>(surface->w - 2) * (surface->h - 2) * 4);
    for (int frame = 0; frame < frames; ++frame) {
        const auto fraction = world ? world->captureFrame(static_cast<double>(frame) / (frames - 1), 1.0 / fps)
                                    : tile->captureFrame(frame, frames, fps);
        SDL_SetRenderDrawColor(renderer, 19, 27, 40, 255);
        SDL_RenderClear(renderer);
        scene->render(static_cast<double>(fps));
        if (!SDL_RenderPresent(renderer) || !writeFrame(surface, fraction, pixels, output)) return false;
    }
    return !tile || tile->captureComplete();
}
}

int captureScene(int argc, char* argv[]) {
    if (argc == 3 && std::string_view(argv[2]) == "--supports-smooth-capture") return 0;
    int width = 0, height = 0, frames = 0, fps = 30;
    const std::string_view id = argc > 2 ? argv[2] : "";
    if ((argc != 7 && argc != 8) || (id != "world" && id != "camp" && id != "jump" && id != "swim")
        || !parseInt(argv[3], width) || !parseInt(argv[4], height) || !parseInt(argv[5], frames)
        || (argc == 8 && !parseInt(argv[7], fps)) || (fps != 30 && fps != 60)
        || width < 320 || width > 1920 || height < 320 || height > 1920
        || frames < 3 * fps || frames > 30 * fps) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Invalid capture arguments");
        return 2;
    }
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto* surface = SDL_CreateSurface(width + 2, height + 2, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    auto* output = SDL_IOFromFile(argv[6], "wb");
    bool success = false;
    if (renderer && output) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        success = record(renderer, surface, id, frames, fps, output);
    }
    if (output && !SDL_CloseIO(output)) success = false;
    if (!success) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Capture failed: %s", SDL_GetError());
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_DestroySurface(surface);
    SDL_Quit();
    return success ? 0 : 1;
}
