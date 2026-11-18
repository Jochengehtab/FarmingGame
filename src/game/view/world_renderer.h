#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "game/view/water_surface.h"

#include "game/model/world_model.h"
#include "engine/utils/helper.h"

class WorldRenderer {
public:
    WorldRenderer(SDL_Renderer* renderer, WorldModel& worldModel)
        : renderer(renderer),
          worldModel(worldModel)
    {
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                    SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);

        waterTexture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888,
                                         SDL_TEXTUREACCESS_STREAMING, MAP_WIDTH, MAP_HEIGHT);
        if (waterTexture) {
            SDL_SetTextureScaleMode(waterTexture, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(waterTexture, SDL_BLENDMODE_BLEND);
            refreshWater(0);
        }
    }


    ~WorldRenderer() {
        if (waterTexture) SDL_DestroyTexture(waterTexture);
        if (texture) SDL_DestroyTexture(texture);
    }

    void update(double dt) {
        constexpr double framesPerSecond = 10.0;
        const auto previousFrame = std::floor(waterTime * framesPerSecond);
        waterTime += std::max(0.0, dt);
        const auto frame = std::floor(waterTime * framesPerSecond);
        if (waterTexture && frame != previousFrame) refreshWater(frame);
    }

    void render(const float zoom, const float offX, const float offY) const {
        // Sync texture if model changed
        if (worldModel.isDirty()) {
            SDL_UpdateTexture(texture, nullptr, worldModel.getPixels().data(), MAP_WIDTH * sizeof(uint32_t));
            worldModel.clearDirty();
        }
        // 1. Draw the map
        const SDL_FRect dst = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
        SDL_RenderTexture(renderer, texture, nullptr, &dst);

        if (waterTexture) SDL_RenderTexture(renderer, waterTexture, nullptr, &dst);

        // 2. Draw the selected square
        renderSelection(zoom, offX, offY);
    }


private:
    double waterTime = 0.0;
    SDL_Renderer* renderer;
    WorldModel& worldModel;
    SDL_Texture* texture;

    static constexpr int waterWidth = MAP_WIDTH / PIXEL_SIZE;
    static constexpr int waterHeight = MAP_HEIGHT / PIXEL_SIZE;
    SDL_Texture* waterTexture;

    void refreshWater(double frame) {
        using Kind = WorldModel::WaterKind;
        using WaterSurface::Style;
        const int tide = static_cast<int>(std::fmod(frame * 0.5, WaterSurface::size * 6));
        const int straight = static_cast<int>(std::fmod(frame, WaterSurface::size));
        const int diagonal = static_cast<int>(std::fmod(frame * std::sqrt(0.5), WaterSurface::size));
        constexpr auto deepWater = WaterSurface::rgba(DEEP_WATER);
        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(waterTexture, nullptr, &pixels, &pitch)) return;

        // Match the terrain texture's resolution so both sample the same shoreline pixels at any zoom.
        for (int gy = 0; gy < waterHeight; ++gy) {
            const int y = gy * PIXEL_SIZE;
            auto* row = static_cast<char*>(pixels) + y * pitch;
            auto* blocks = reinterpret_cast<std::uint32_t*>(row);
            for (int gx = 0; gx < waterWidth; ++gx) {
                const int x = gx * PIXEL_SIZE;
                const auto kind = worldModel.getWaterKindAt(x, y);
                if (kind == Kind::None) {
                    std::fill_n(blocks + x, PIXEL_SIZE, 0);
                    continue;
                }

                const bool river = kind == Kind::River;
                const bool deep = worldModel.getPixels()[idx(x, y)] == deepWater;
                const auto style = river ? Style::River : deep ? Style::Deep : Style::Shallow;
                int sx = gx - tide, sy = gy + tide / 3;
                if (river) {
                    const auto flow = worldModel.getRiverFlowAt(x, y);
                    const int stream = flow.x != 0 && flow.y != 0 ? diagonal : straight;
                    sx = gx - static_cast<int>(std::round(flow.x)) * stream;
                    sy = gy - static_cast<int>(std::round(flow.y)) * stream;
                } else if (kind == Kind::Lake) {
                    sx = gx + tide / 2;
                }
                auto pixel = (WaterSurface::sample(style, sx, sy) & 0xffffff00u) | 190u;

                const int wetNeighbors = (worldModel.getWaterKindAt(x - PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x + PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y - PIXEL_SIZE) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y + PIXEL_SIZE) != Kind::None);
                if (wetNeighbors < 4 && (!river || wetNeighbors >= 3)) {
                    const auto foam = WaterSurface::bankFoam(gx + 2 * gy - tide, 2);
                    if (foam.a >= 170) pixel = WaterSurface::rgba(foam);
                }
                std::fill_n(blocks + x, PIXEL_SIZE, pixel);
            }
            for (int line = 1; line < PIXEL_SIZE; ++line)
                std::memcpy(row + line * pitch, row, MAP_WIDTH * sizeof(std::uint32_t));
        }
        SDL_UnlockTexture(waterTexture);
    }

    void renderSelection(const float zoom, const float offX, const float offY) const {
        const Selection& selection = worldModel.getSelection();

        if (!selection.active) return;

        // Calculate screen position
        const SDL_FRect sr = {
            offX + static_cast<float>(selection.x) * zoom,
            offY + static_cast<float>(selection.y) * zoom,
            static_cast<float>(PIXEL_SIZE) * zoom,
            static_cast<float>(PIXEL_SIZE) * zoom
        };

        const float thickness = std::max(1.0f, zoom);

        SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

        SDL_FRect borders[4];
        borders[0] = {sr.x, sr.y, sr.w, thickness};
        borders[1] = {sr.x, sr.y + sr.h - thickness, sr.w, thickness};
        borders[2] = {sr.x, sr.y, thickness, sr.h};
        borders[3] = {sr.x + sr.w - thickness, sr.y, thickness, sr.h};

        SDL_RenderFillRects(renderer, borders, 4);
    }
};