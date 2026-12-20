// Camera-only adapter compiled against the original models and renderers.
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#if __has_include("game/view/world_renderer.h")
#include "game/view/world_renderer.h"
#define STRUCTURED_WORLD
#else
#include "map.h"
#endif
#if __has_include("game/view/tile_renderer.h")
#include "game/core/types.h"
#include "game/view/tile_renderer.h"
#define TILE_WORLD
uint32_t g_tilesRendered = 0;
#endif

namespace {
// Render on whole pixels and interpolate the final camera translation. The
// overscan leaves one pixel available at each edge, as in the live recorder.
bool writeFrame(SDL_Surface* surface, SDL_FPoint fraction, std::vector<Uint8>& frame, SDL_IOStream* output) {
    if (!SDL_LockSurface(surface)) return false;
    const int rowBytes = (surface->w - 2) * 4;
    const int fx = static_cast<int>(std::round(fraction.x * 256));
    const int fy = static_cast<int>(std::round(fraction.y * 256));
    const auto* pixels = static_cast<const Uint8*>(surface->pixels);
    for (int y = 0; y < surface->h - 2; ++y) {
        const auto* upper = pixels + y * surface->pitch;
        const auto* lower = upper + surface->pitch;
        auto* destination = frame.data() + static_cast<size_t>(y) * rowBytes;
        if (!fx && !fy) {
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

template<class View> void advance(View& view, double dt) {
    if constexpr (requires { view.update(dt); }) view.update(dt);
}

template<class Draw> bool record(SDL_Renderer* renderer, SDL_Surface* surface, SDL_IOStream* output,
                                 int frames, Draw draw) {
    std::vector<Uint8> pixels(static_cast<size_t>(surface->w - 2) * (surface->h - 2) * 4);
    for (int frame = 0; frame < frames; ++frame) {
        const double t = static_cast<double>(frame) / (frames - 1);
        const float eased = static_cast<float>(t * t * (3 - 2 * t));
        SDL_SetRenderDrawColor(renderer, 19, 27, 40, 255);
        SDL_RenderClear(renderer);
        const auto fraction = draw(eased);
        if (!SDL_RenderPresent(renderer) || !writeFrame(surface, fraction, pixels, output)) return false;
    }
    return true;
}

bool worldCapture(SDL_Renderer* renderer, SDL_Surface* surface, SDL_IOStream* output, int frames, int fps) {
#ifdef STRUCTURED_WORLD
    // Older versions have an uninitialized legacy player member. Static
    // storage zero-initializes it before the original constructor runs.
    static WorldModel model;
    WorldRenderer view(renderer, model);
#else
    Map map(renderer);
#endif
    const float fit = std::max(static_cast<float>(surface->w) / MAP_WIDTH,
                               static_cast<float>(surface->h) / MAP_HEIGHT);
    const float zoom = std::ceil(1.15f * fit * 4) / 4;
    return record(renderer, surface, output, frames, [&](float eased) {
        const float x = -(MAP_WIDTH * zoom - surface->w) * (0.15f + 0.7f * eased);
        const float y = -(MAP_HEIGHT * zoom - surface->h) * (0.35f + 0.3f * eased);
#ifdef STRUCTURED_WORLD
        advance(view, 1.0 / fps);
        view.render(zoom, std::floor(x), std::floor(y));
#else
        SDL_FRect destination{std::floor(x), std::floor(y), MAP_WIDTH * zoom, MAP_HEIGHT * zoom};
        SDL_RenderTexture(renderer, map.getTexture(), nullptr, &destination);
#endif
        return SDL_FPoint{x - std::floor(x), y - std::floor(y)};
    });
}

#ifdef TILE_WORLD
template<class Model> Model makeTileModel(const Selection& selection) {
    if constexpr (std::is_constructible_v<Model, const Selection&>) return Model(selection);
    else return Model();
}

// Select a reproducible view with both land and water from the actual terrain.
SDL_Point terrainCenter(TileModel& model) {
    SDL_Point best{128, 128};
    int bestScore = -1;
    for (int y = 80; y < std::min(TILE_SIZE - 80, 600); y += 40) {
        for (int x = 80; x < std::min(TILE_SIZE - 80, 600); x += 40) {
            std::array<int, 8> counts{};
            for (int dy = -28; dy <= 28; dy += 7)
                for (int dx = -28; dx <= 28; dx += 7)
                    ++counts[static_cast<size_t>(model.getBiome(x + dx, y + dy))];
            const int water = counts[0] + counts[1];
            const int score = 5 * std::min(water, 81 - water)
                + 12 * static_cast<int>(std::count_if(counts.begin(), counts.end(), [](int n) { return n > 0; }));
            if (score > bestScore) {
                best = {x, y};
                bestScore = score;
            }
        }
    }
    return best;
}

bool terrainCapture(SDL_Renderer* renderer, SDL_Surface* surface, SDL_IOStream* output, int frames, int fps) {
    static WorldModel world;
    world.selectTile(960, 540);
    auto model = makeTileModel<TileModel>(world.getSelection());
    TileRenderer view(renderer, model);
    const auto center = terrainCenter(model);
    float zoom = 0.85f * std::min(surface->w, surface->h) / 1080.0f;
#if __has_include("game/view/water_surface.h")
    // The later cached ground uses a separate raster, so keep its scale
    // integral during the camera pan, just like the current game capture.
    zoom = std::max(0.5f, std::round(zoom * WaterSurface::worldPixelSize) / WaterSurface::worldPixelSize);
#endif
    return record(renderer, surface, output, frames, [&](float eased) {
        const float tx = center.x - 7 + 14 * eased;
        const float ty = center.y + 4 - 8 * eased;
        const float x = surface->w / 2.0f - (tx - ty) * TILE_WIDTH / 2.0f * zoom;
        const float y = surface->h / 2.0f - (tx + ty) * TILE_HEIGHT / 2.0f * zoom;
        advance(view, 1.0 / fps);
        view.render(zoom, std::floor(x), std::floor(y), surface->w, surface->h);
        return SDL_FPoint{x - std::floor(x), y - std::floor(y)};
    });
}
#endif
}

int main(int argc, char** argv) {
    if (argc != 8 || std::string_view(argv[1]) != "--capture-scene") return 2;
    const std::string_view scene = argv[2];
    const int width = std::atoi(argv[3]), height = std::atoi(argv[4]);
    const int frames = std::atoi(argv[5]), fps = std::atoi(argv[7]);
    if (width < 320 || width > 1920 || height < 320 || height > 1920 || fps != 60 || frames < 2) return 2;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    auto* surface = SDL_CreateSurface(width + 2, height + 2, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = surface ? SDL_CreateSoftwareRenderer(surface) : nullptr;
    auto* output = SDL_IOFromFile(argv[6], "wb");
    bool success = false;
    if (renderer && output) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        if (scene == "world") success = worldCapture(renderer, surface, output, frames, fps);
#ifdef TILE_WORLD
        else if (scene == "terrain") success = terrainCapture(renderer, surface, output, frames, fps);
#endif
    }
    if (output && !SDL_CloseIO(output)) success = false;
    if (!success) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Historical capture failed: %s", SDL_GetError());
    if (renderer) SDL_DestroyRenderer(renderer);
    if (surface) SDL_DestroySurface(surface);
    SDL_Quit();
    return success ? 0 : 1;
}
