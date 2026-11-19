#pragma once

#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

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
            cacheWaterCells();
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

    struct WaterCell {
        WorldModel::WaterKind kind;
        std::int8_t dx, dy;
        bool foam;
    };
    std::vector<WaterCell> waterCells;

    void cacheWaterCells() {
        using Kind = WorldModel::WaterKind;
        waterCells.resize(waterWidth * waterHeight);
        for (int gy = 0; gy < waterHeight; ++gy) {
            for (int gx = 0; gx < waterWidth; ++gx) {
                const int x = gx * PIXEL_SIZE, y = gy * PIXEL_SIZE;
                auto& cell = waterCells[gy * waterWidth + gx];
                cell.kind = worldModel.getWaterKindAt(x, y);
                if (cell.kind == Kind::None) continue;
                const bool river = cell.kind == Kind::River;
                if (river) {
                    const auto flow = worldModel.getRiverFlowAt(x, y);
                    cell.dx = static_cast<std::int8_t>(std::round(flow.x));
                    cell.dy = static_cast<std::int8_t>(std::round(flow.y));
                }
                const int wetNeighbors = (worldModel.getWaterKindAt(x - PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x + PIXEL_SIZE, y) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y - PIXEL_SIZE) != Kind::None)
                                       + (worldModel.getWaterKindAt(x, y + PIXEL_SIZE) != Kind::None);
                cell.foam = wetNeighbors < 4 && (!river || wetNeighbors >= 3);
            }
        }
    }

    void refreshWater(double frame) {
        using Kind = WorldModel::WaterKind;
        using WaterSurface::Style;
        constexpr int tidePeriod = WaterSurface::size * 6;
        const int tide = static_cast<int>(std::fmod(frame * 0.5, tidePeriod));
        const int straight = static_cast<int>(std::fmod(frame, WaterSurface::size));
        const int diagonal = static_cast<int>(std::fmod(frame * std::sqrt(0.5), WaterSurface::size));
        constexpr auto deepWater = WaterSurface::rgba(DEEP_WATER);
        // Use the full coordinate range to preserve the exact authored foam pattern.
        static const auto foamColors = [] {
            std::array<std::uint32_t, tidePeriod + waterWidth + 2 * waterHeight> colors{};
            for (int i = 0; i < static_cast<int>(colors.size()); ++i) {
                const auto foam = WaterSurface::bankFoam(i - tidePeriod, 2);
                if (foam.a >= 170) colors[i] = WaterSurface::rgba(foam);
            }
            return colors;
        }();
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
                const auto& cell = waterCells[gy * waterWidth + gx];
                const auto kind = cell.kind;
                if (kind == Kind::None) {
                    std::fill_n(blocks + x, PIXEL_SIZE, 0);
                    continue;
                }

                const bool river = kind == Kind::River;
                const bool deep = worldModel.getPixels()[idx(x, y)] == deepWater;
                const auto style = river ? Style::River : deep ? Style::Deep : Style::Shallow;
                int sx = gx - tide, sy = gy + tide / 3;
                if (river) {
                    const int stream = cell.dx != 0 && cell.dy != 0 ? diagonal : straight;
                    sx = gx - cell.dx * stream;
                    sy = gy - cell.dy * stream;
                } else if (kind == Kind::Lake) {
                    sx = gx + tide / 2;
                }
                auto pixel = (WaterSurface::sample(style, sx, sy) & 0xffffff00u) | 190u;

                if (cell.foam) {
                    const auto foam = foamColors[gx + 2 * gy - tide + tidePeriod];
                    if (foam) pixel = foam;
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
