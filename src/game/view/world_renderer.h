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

    void render(const float zoom, const float offX, const float offY) const {
        // Sync texture if model changed
        if (worldModel.isDirty()) {
            SDL_UpdateTexture(texture, nullptr, worldModel.getPixels().data(), MAP_WIDTH * sizeof(uint32_t));
            worldModel.clearDirty();
        }
        // 1. Draw the map
        const SDL_FRect dst = { offX, offY, MAP_WIDTH * zoom, MAP_HEIGHT * zoom };
        SDL_RenderTexture(renderer, texture, nullptr, &dst);

        // 2. Draw the selected square
        renderSelection(zoom, offX, offY);
    }


private:
    SDL_Renderer* renderer;
    WorldModel& worldModel;
    SDL_Texture* texture;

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