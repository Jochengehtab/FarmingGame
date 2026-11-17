#pragma once

#include <SDL3/SDL.h>
#include <algorithm>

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
    }


    ~WorldRenderer() {
        if (texture) SDL_DestroyTexture(texture);
    }

    void update(double dt) { waterTime += std::max(0.0, dt); }

    void render(const float zoom, const float offX, const float offY) const {
        // Sync texture if model changed
        if (worldModel.isDirty()) {
            SDL_UpdateTexture(texture, nullptr, worldModel.getPixels().data(), MAP_WIDTH * sizeof(uint32_t));
            worldModel.clearDirty();
        }
        // 1. Draw the map
        const SDL_FRect dst = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
        SDL_RenderTexture(renderer, texture, nullptr, &dst);

        renderWater(zoom, offX, offY);

        // 2. Draw the selected square
        renderSelection(zoom, offX, offY);
    }


private:
    double waterTime = 0.0;
    SDL_Renderer* renderer;
    WorldModel& worldModel;
    SDL_Texture* texture;

    void renderWater(float zoom, float offX, float offY) const {
        if (zoom <= 0) return;
        using Kind = WorldModel::WaterKind;
        int width, height;
        SDL_GetRenderOutputSize(renderer, &width, &height);
        const int left = std::clamp(static_cast<int>(std::floor((-offX / zoom - 24) / PIXEL_SIZE)), 0, MAP_WIDTH / PIXEL_SIZE);
        const int right = std::clamp(static_cast<int>(std::ceil(((width - offX) / zoom + 24) / PIXEL_SIZE)), 0, MAP_WIDTH / PIXEL_SIZE);
        const int top = std::clamp(static_cast<int>(std::floor((-offY / zoom - 24) / PIXEL_SIZE)), 0, MAP_HEIGHT / PIXEL_SIZE);
        const int bottom = std::clamp(static_cast<int>(std::ceil(((height - offY) / zoom + 24) / PIXEL_SIZE)), 0, MAP_HEIGHT / PIXEL_SIZE);
        SDL_BlendMode blend;
        Uint8 oldR, oldG, oldB, oldA;
        SDL_GetRenderDrawBlendMode(renderer, &blend);
        SDL_GetRenderDrawColor(renderer, &oldR, &oldG, &oldB, &oldA);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        auto pixel = [&](float x, float y, Kind kind, Uint8 alpha) {
            const float sx = std::floor(x * zoom + offX), sy = std::floor(y * zoom + offY);
            if (sx < 0 || sy < 0 || sx >= width || sy >= height) return;
            // Check the actual destination pixel too, so zooming never paints over a bank.
            if (worldModel.getWaterKindAt(x, y) != kind
                || worldModel.getWaterKindAt((sx + 0.5f - offX) / zoom, (sy + 0.5f - offY) / zoom) != kind) return;
            SDL_SetRenderDrawColor(renderer, 157, 206, 220, alpha);
            SDL_RenderPoint(renderer, sx, sy);
        };
        for (int gy = top; gy < bottom; ++gy) for (int gx = left; gx < right; ++gx) {
            const float x = (gx + 0.5f) * PIXEL_SIZE, y = (gy + 0.5f) * PIXEL_SIZE;
            const auto kind = worldModel.getWaterKindAt(x, y);
            if (kind == Kind::None) continue;
            uint32_t hash = static_cast<uint32_t>(gx) * 374761393u + static_cast<uint32_t>(gy) * 668265263u;
            hash = (hash ^ (hash >> 13)) * 1274126177u;
            const double offset = (hash & 65535u) / 65536.0;
            if (kind == Kind::River) {
                if (hash % 3 != 0) continue;
                const auto flow = worldModel.getRiverFlowAt(x, y);
                const float phase = static_cast<float>(std::fmod(waterTime / 3.0 + offset, 1.0));
                const float px = x + flow.x * (phase - 0.5f) * 6.0f;
                const float py = y + flow.y * (phase - 0.5f) * 6.0f;
                const auto alpha = static_cast<Uint8>(std::sin(phase * 3.14159265f) * 78);
                // Tiny straight dashes, deliberately unlike the larger isometric ripples.
                for (float t = -1.2f; t <= 1.2f; t += 1.0f / std::max(zoom, 0.25f))
                    pixel(px + flow.x * t, py + flow.y * t, kind, alpha);
            } else {
                if (hash % 24 == 0) {
                    const float phase = static_cast<float>(waterTime * 0.65 + offset * 6.2831853);
                    const auto alpha = static_cast<Uint8>(8 + (std::sin(phase) + 1) * 5);
                    const float px = x + std::sin(phase * 0.7f) * 1.5f;
                    for (float dx = -3; dx <= 3; dx += 1.0f / std::max(zoom, 0.25f)) pixel(px + dx, y, kind, alpha);
                }
                if (kind != Kind::Sea || hash % 251 != 0) continue;
                const float cycle = static_cast<float>(std::fmod(waterTime / 6.0 + offset, 1.0));
                if (cycle >= 0.45f) continue;
                const float t = cycle / 0.45f;
                const auto alpha = static_cast<Uint8>(std::sin(t * 3.14159265f) * 58);
                const float span = 6.0f + ((hash >> 16) & 7u);
                for (float dx = -span; dx <= span; dx += 1.5f) {
                    const float waveY = y + t * 5.0f - std::cos(dx / span * 1.5707963f);
                    pixel(x + dx, waveY, kind, alpha);
                    pixel(x + dx - 1, waveY + 3, kind, alpha / 3);
                }
            }
        }
        SDL_SetRenderDrawColor(renderer, oldR, oldG, oldB, oldA);
        SDL_SetRenderDrawBlendMode(renderer, blend);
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