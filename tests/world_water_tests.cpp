#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "game/model/world_model.h"
#include "game/view/world_renderer.h"

static void check(bool condition, const char* message) {
    if (!condition) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}

int main() {
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    check(SDL_Init(SDL_INIT_VIDEO), "Initialize headless world-water renderer");
    WorldModel world;
    using Kind = WorldModel::WaterKind;
    int sea = 0, rivers = 0, lakes = 0;
    SDL_Point river{};
    for (int y = 2; y < MAP_HEIGHT; y += PIXEL_SIZE) for (int x = 2; x < MAP_WIDTH; x += PIXEL_SIZE) {
        const auto kind = world.getWaterKindAt(x, y);
        sea += kind == Kind::Sea; rivers += kind == Kind::River; lakes += kind == Kind::Lake;
        const auto flow = world.getRiverFlowAt(x, y);
        if (kind != Kind::River) {
            check(flow.x == 0 && flow.y == 0, "Ocean, lakes and dry land never acquire river currents");
            continue;
        }
        river = {x, y};
        check(std::abs(std::hypot(flow.x, flow.y) - 1.0f) < 0.0001f, "Every river cell has a normalized flow direction");
        const auto next = world.getWaterKindAt(x + std::round(flow.x) * PIXEL_SIZE, y + std::round(flow.y) * PIXEL_SIZE);
        check(next != Kind::None || x < PIXEL_SIZE || y < PIXEL_SIZE || x >= MAP_WIDTH - PIXEL_SIZE || y >= MAP_HEIGHT - PIXEL_SIZE,
              "Rivers join another river, a lake, the sea or the map boundary without dry gaps");
        if (rivers % 37 == 0) {
            int px = x, py = y, steps = 0;
            while (world.getWaterKindAt(px, py) == Kind::River && steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE)) {
                const auto direction = world.getRiverFlowAt(px, py);
                px += static_cast<int>(std::round(direction.x)) * PIXEL_SIZE;
                py += static_cast<int>(std::round(direction.y)) * PIXEL_SIZE;
                ++steps;
            }
            check(steps < MAP_WIDTH * MAP_HEIGHT / (PIXEL_SIZE * PIXEL_SIZE), "River drainage never loops back on itself");
        }
    }
    check(sea > 100 && rivers > 100, "The main map contains distinct ocean and river networks");
    check(world.getPixels()[idx(river.x, river.y)] != WorldModel::packColor(SHALLOW_WATER.r, SHALLOW_WATER.g, SHALLOW_WATER.b, 255),
          "River channels have a distinct color from coastal sea water");
    check(world.getWaterKindAt(-0.1f, 0) == Kind::None && world.getWaterKindAt(MAP_WIDTH, 0) == Kind::None,
          "Water queries outside the map are dry and safe");
    const auto terrain = world.getPixels();
    auto* surface = SDL_CreateSurface(960, 540, SDL_PIXELFORMAT_RGBA32);
    auto* renderer = SDL_CreateSoftwareRenderer(surface);
    check(renderer != nullptr, "Create world-water preview renderer");
    {
        WorldRenderer view(renderer, world);
        auto snapshot = [&] {
            SDL_SetRenderDrawColor(renderer, 7, 11, 13, 17);
            SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_ADD);
            view.render(0.5f, 0, 0);
            SDL_RenderPresent(renderer);
            Uint8 r, g, b, a; SDL_BlendMode blend;
            SDL_GetRenderDrawColor(renderer, &r, &g, &b, &a);
            SDL_GetRenderDrawBlendMode(renderer, &blend);
            check(r == 7 && g == 11 && b == 13 && a == 17 && blend == SDL_BLENDMODE_ADD,
                  "Water effects restore drawing state for the UI");
            std::vector<uint32_t> result(960 * 540);
            for (int y = 0; y < 540; ++y) {
                const auto* row = reinterpret_cast<const uint32_t*>(static_cast<const unsigned char*>(surface->pixels) + y * surface->pitch);
                std::copy_n(row, 960, result.data() + y * 960);
            }
            return result;
        };
        const auto first = snapshot();
        view.update(0.75);
        const auto second = snapshot();
        int seaChanges = 0, riverChanges = 0;
        for (int y = 0; y < 540; ++y) for (int x = 0; x < 960; ++x) {
            if (first[y * 960 + x] == second[y * 960 + x]) continue;
            const auto kind = world.getWaterKindAt((x + 0.5f) * 2, (y + 0.5f) * 2);
            check(kind != Kind::None, "Animated glints, waves and dashes never paint over land");
            seaChanges += kind == Kind::Sea; riverChanges += kind == Kind::River;
        }
        check(seaChanges > 10 && riverChanges > 5, "Ocean waves and river dashes both animate after the base texture is clean");
        check(world.getPixels() == terrain && !world.isDirty(), "Water animation never changes terrain colors or selection seeds");
        world.selectTile(river.x, river.y);
        const auto selection = world.getSelection();
        check(WorldModel::packColor(selection.selectionColor.r, selection.selectionColor.g,
              selection.selectionColor.b, selection.selectionColor.a) == terrain[idx(selection.x, selection.y)],
              "GO INTO still uses the unanimated underlying map color");
    }
    SDL_DestroyRenderer(renderer); SDL_DestroySurface(surface); SDL_Quit();
    std::printf("Main-map water: %d sea, %d river, %d lake cells; routing and animation checks passed.\n", sea, rivers, lakes);
}
